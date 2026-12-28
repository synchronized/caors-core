// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/plan_set.h"
#include "caors/containers/map.h"
#include "caors/containers/set.h"
#include "caors/containers/small_vector.h"

#include "../../base/utf8.h"
#include "../detail/map_key.h"
#include "../io/write_value.h"
#include "caors/data/builder.h"
#include "caors/data/detail/sequence_draft.h"
#include "caors/meta/cap/associative/contract.h"
#include "caors/meta/cap/sequence/visit.h"
#include "caors/meta/cap/set/contract.h"
#include "caors/meta/detail/type/access.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/error.h"
#include "plan_set_data.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <ranges>

namespace caors::serialization {
namespace {

unexpected<plan_error> failure(error cause) { return unexpected{plan_error{cause}}; }

unexpected<plan_error> at_field(plan_error reason, std::string_view name) {
  reason.path.emplace(reason.path.begin(), name);
  return unexpected{std::move(reason)};
}

result<void, plan_error> freeze_codec_references(const cap::codec_data& codec,
                                                 const detail::plan_set_data& plans,
                                                 detail::plan_node& node) {
  if (!codec.references)
    return {};
  auto& fields = node.codec_reference_fields.emplace();
  if (codec.references->empty())
    return {};
  const schema_record* record = nullptr;
  if (codec.schema) {
    const auto nodes = codec.schema->nodes();
    const auto* shape = &nodes[codec.schema->root()];
    if (const auto* optional = std::get_if<schema_optional>(shape))
      shape = &nodes[optional->element];
    record = std::get_if<schema_record>(shape);
    if (!record && !std::holds_alternative<schema_opaque>(*shape))
      return failure(errc::invalid_type);
  }
  for (const auto& field : *codec.references) {
    if (field.name.empty() || !caors::detail::is_valid_utf8(field.name) ||
        (record && std::ranges::find(record->fields, field.name, &schema_field::name) ==
                       record->fields.end()))
      return at_field(plan_error{errc::invalid_field}, field.name);
    const auto child = detail::codec_child(plans, node, field.child);
    if (!child)
      return at_field(plan_error{errc::unsupported}, field.name);
    if (!fields.emplace(field.name, *child).second)
      return at_field(plan_error{errc::duplicate_field}, field.name);
  }
  return {};
}

template <typename T, auto Convert>
result<caors::value, plan_error> read_scalar(const meta::cap::scalar_ops* ops,
                                             const meta::const_any_ref& input,
                                             const execution_options& options) {
  T value{};
  if (!ops || !(ops->*Convert) || !(ops->*Convert)(input.data(), value))
    return failure(errc::invalid_type);
  if constexpr (std::same_as<T, std::string_view>) {
    if (value.size() > options.max_string_bytes)
      return failure(std::make_error_code(std::errc::value_too_large));
    auto text = caors::value::text(value);
    if (!text)
      return failure(errc::invalid_argument);
    return std::move(*text);
  } else {
    return caors::value{value};
  }
}

result<caors::value, plan_error> read_guid(const meta::cap::scalar_ops*,
                                           const meta::const_any_ref& input,
                                           const execution_options&) {
  return caors::value{*static_cast<const caors::guid*>(input.data())};
}

struct scalar_encoding {
  caors::value_kind kind;
  detail::scalar_reader read;
};

template <typename T, auto Convert>
scalar_encoding encoding_for(caors::value_kind kind, const meta::cap::scalar_ops& ops) {
  return {kind, ops.*Convert ? &read_scalar<T, Convert> : nullptr};
}

// 空 optional 表示没有标量策略；已选策略的空读函数表示仅可恢复。
std::optional<scalar_encoding> scalar_strategy(const meta::type& type,
                                               const meta::cap::scalar_ops* ops) {
  using kind = caors::value_kind;
  using scalar = meta::cap::scalar_ops;
  if (!ops && type.id() == type_id_of<caors::guid>())
    return scalar_encoding{kind::guid, &read_guid};
  if (!ops || !ops->valid() || ops->string_borrows_input)
    return std::nullopt;
  using enum meta::cap::scalar_kind;
  switch (ops->kind) {
  case boolean:
    return encoding_for<bool, &scalar::to_bool>(kind::boolean, *ops);
  case signed_integer:
    if (ops->size > sizeof(std::int64_t))
      return std::nullopt;
    return encoding_for<std::int64_t, &scalar::to_i64>(kind::int64, *ops);
  case unsigned_integer:
    if (ops->size > sizeof(std::uint64_t))
      return std::nullopt;
    return encoding_for<std::uint64_t, &scalar::to_u64>(kind::uint64, *ops);
  case character:
  case string:
    return encoding_for<std::string_view, &scalar::to_string>(kind::string, *ops);
  case floating_point:
    if (ops->holds<float>())
      return encoding_for<float, &scalar::to_f32>(kind::float32, *ops);
    return encoding_for<double, &scalar::to_f64>(kind::float64, *ops);
  case none:
    return std::nullopt;
  }
  return std::nullopt;
}

bool key_strategy(const detail::plan_node& key) {
  if (key.codec) {
    const auto* schema = key.codec.schema();
    return schema && detail::is_map_key_schema(schema->nodes()[schema->root()]);
  }
  return key.reference || key.enumeration ||
         (key.is_scalar() && caors::is_map_key_kind(key.scalar_kind));
}

struct strategy_candidate {
  type_id id;
  std::string_view name;
  bool requested;
  bool available;
  bool implicit;
};

template <typename C>
strategy_candidate candidate(const meta::type& type, bool available, bool implicit = true,
                             bool requested = false) {
  return {meta::cap::contract_id<C>(), use_capability<C>::name,
          requested || type.metadata().find<use_capability<C>>(), available, implicit};
}

// 空协议 ID 表示 Record。默认候选没有先后顺序；诊断同时保留所有冲突项及外层字段路径。
result<type_id, plan_error> select_strategy(std::span<const strategy_candidate> options,
                                            bool registered_codec) {
  const bool explicit_choice = std::ranges::any_of(options, &strategy_candidate::requested);
  if (!explicit_choice && registered_codec)
    return meta::cap::contract_id<cap::codec>();
  const strategy_candidate* first = nullptr;
  plan_error issue{errc::invalid_type};
  for (const auto& opt : options) {
    if (!(explicit_choice ? opt.requested : opt.implicit && opt.available))
      continue;
    if (!first) {
      first = &opt;
    } else {
      if (issue.candidates.empty())
        issue.candidates.emplace_back(first->name);
      issue.candidates.emplace_back(opt.name);
    }
  }
  if (!issue.candidates.empty())
    return unexpected{std::move(issue)};
  if (!first)
    return failure(errc::unsupported);
  if (!first->available) {
    issue.cause = errc::unsupported;
    issue.candidates.emplace_back(first->name);
    return unexpected{std::move(issue)};
  }
  return first->id;
}

class plan_compiler {
public:
  explicit plan_compiler(detail::plan_set_data& plans) : plans_(plans) {}

  result<std::size_t, plan_error> compile(const meta::type& type, std::size_t depth) {
    return detail::diagnostic_context{type, plan_phase::build}.finish(compile_node(type, depth));
  }

private:
  result<std::size_t, plan_error> compile_node(const meta::type& type, std::size_t depth) {
    const auto previous = indices_.find(type.id().value());
    if (previous != indices_.end())
      return previous->second;
    if (depth > 256)
      return failure(errc::recursion_limit);
    const auto index = plans_.nodes.size();
    indices_.emplace(type.id().value(), index);
    plans_.nodes.emplace_back().native = type;
    plans_.nodes[index].storage = type.storage_ops();
    plans_.nodes[index].native_ops = type.native_ops();
    const auto* policy = type.metadata().find<record>();
    std::optional<meta::construction> construction;
    std::span<const caors::string> bound_fields;
    for (const auto signature : type.constructions()) {
      const auto* ctor = signature.metadata().find<constructor_binding>();
      const auto* factory = signature.metadata().find<factory_binding>();
      if (!ctor && !factory)
        continue;
      if (construction || (ctor && signature.source() != meta::construction_source::constructor) ||
          (factory && signature.source() != meta::construction_source::factory))
        return failure(errc::invalid_argument);
      construction = signature;
      bound_fields = ctor ? ctor->fields : factory->fields;
    }
    const auto* schema = type.metadata().find<variant_schema>();
    const auto* local = meta::detail::type_access::registered_record_of(type);
    const auto* codec = local ? static_cast<const meta::cap::binding<cap::codec>*>(
                                    local->find_capability(meta::cap::contract_id<cap::codec>()))
                              : nullptr;
    const auto* variant = meta::cap::detail::selected_binding<meta::cap::variant>(type);
    const auto* scalar_binding = meta::cap::detail::selected_binding<meta::cap::scalar>(type);
    const auto scalar = scalar_strategy(type, scalar_binding ? &scalar_binding->ops : nullptr);
    const auto* seq = meta::cap::detail::selected_binding<meta::cap::sequence>(type);
    const auto* identity = meta::cap::detail::selected_binding<meta::cap::sequence_identity>(type);
    const auto* map = meta::cap::detail::selected_binding<meta::cap::associative>(type);
    const auto* set = meta::cap::detail::selected_binding<meta::cap::set>(type);
    const auto* optional = meta::cap::detail::selected_binding<meta::cap::optional>(type);
    const auto* enumeration = meta::cap::detail::selected_binding<meta::cap::enumeration>(type);
    const auto* owner = meta::cap::detail::selected_binding<meta::cap::owned_object>(type);
    const bool named_enum = enumeration && !enumeration->data.entries.empty();
    const auto* reference =
        meta::cap::detail::selected_binding<meta::cap::identity_reference>(type);
    const auto* rep_binding = meta::cap::detail::selected_binding<meta::cap::representation>(type);
    using meta::cap::contract_id;
    const std::array options{
        strategy_candidate{{}, "record", policy || construction, policy != nullptr, false},
        candidate<cap::codec>(type, codec != nullptr, false),
        candidate<meta::cap::variant>(type, variant && schema, false, schema != nullptr),
        candidate<meta::cap::representation>(type, rep_binding != nullptr, false),
        candidate<meta::cap::associative>(type, map != nullptr),
        candidate<meta::cap::sequence>(type, seq && seq->data.owns_elements),
        candidate<meta::cap::set>(type, set != nullptr),
        candidate<meta::cap::optional>(type, optional != nullptr),
        candidate<meta::cap::enumeration>(type, named_enum),
        candidate<meta::cap::scalar>(type, scalar.has_value()),
        candidate<meta::cap::owned_object>(type, owner != nullptr),
        candidate<meta::cap::identity_reference>(type, reference != nullptr)};
    auto choice = select_strategy(options, codec != nullptr);
    if (!choice)
      return unexpected{std::move(choice).error()};
    if (*choice == contract_id<cap::codec>()) {
      if (codec->data.owner != type.id() || !cap::codec::validate(*codec))
        return failure(errc::invalid_argument);
      if (codec->data.schema &&
          bool(codec->data.schema->validate(caors::value{})) != codec->data.nullable)
        return failure(errc::invalid_type);
      auto& field_ops = plans_.nodes[index].codec_field_operations;
      if (codec->ops.write_fields)
        field_ops = field_ops | plan_operation::capture;
      if (codec->ops.construct_fields)
        field_ops = field_ops | plan_operation::construct;
      if (codec->ops.restore_fields)
        field_ops = field_ops | plan_operation::restore_into;
      for (auto resolve : codec->data.dependencies) {
        if (!resolve)
          return failure(errc::invalid_argument);
        auto native = resolve(type);
        if (!plans_.registry.owns(native))
          return failure(errc::invalid_type);
        auto child = compile(native, depth + 1);
        if (!child)
          return child;
        plans_.nodes[index].codec_children.push_back(
            {*child, plans_.registry.resolve(native.id()).stable_id()});
      }
      auto references = freeze_codec_references(codec->data, plans_, plans_.nodes[index]);
      if (!references)
        return unexpected{std::move(references).error()};
      plans_.nodes[index].codec = type.capability<cap::codec>();
      plans_.nodes[index].nullability = codec->data.nullable ? detail::plan_nullability::may_be_null
                                                             : detail::plan_nullability::never_null;
      return index;
    }
    if (*choice == contract_id<meta::cap::owned_object>()) {
      plans_.nodes[index].owner = &owner->ops;
      plans_.nodes[index].nullability = detail::plan_nullability::may_be_null;
      auto candidates = type.capability<meta::cap::owned_object>().candidates();
      if (candidates.empty())
        return failure(errc::unsupported);
      for (const auto& actual : candidates) {
        const auto tag = actual.stable_id();
        const auto* factory =
            meta::cap::detail::candidate_for(type, actual, owner->data.candidate_key);
        if (!tag || !factory || !factory->create)
          return failure(errc::invalid_type);
        auto child = compile(actual, depth + 1);
        if (!child)
          return child;
        plans_.nodes[index].candidates.push_back({tag, *child, factory});
      }
      return index;
    }
    if (*choice == contract_id<meta::cap::enumeration>()) {
      plans_.nodes[index].enumeration = enumeration;
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      return index;
    }
    if (*choice == contract_id<meta::cap::scalar>()) {
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      plans_.nodes[index].scalar_kind = scalar->kind;
      plans_.nodes[index].scalar = scalar->read;
      plans_.nodes[index].scalar_binding = scalar_binding;
      return index;
    }
    if (*choice == contract_id<meta::cap::representation>()) {
      auto facade = type.capability<meta::cap::representation>();
      if (!facade)
        return failure(errc::invalid_type);
      plans_.nodes[index].representation = facade;
      auto child = compile(facade.representation_type(), depth + 1);
      if (!child)
        return child;
      plans_.nodes[index].element_node = *child;
      return index;
    }
    if (*choice == contract_id<meta::cap::identity_reference>()) {
      const auto target = reference->data.target_type(type);
      if (!reference->data.domain || !plans_.registry.owns(target))
        return failure(errc::invalid_type);
      const auto domain = plans_.registry.resolve(reference->data.domain);
      if (!domain || !domain.stable_id() || !target.stable_id())
        return failure(errc::missing_type);
      plans_.nodes[index].reference_declaration = {domain.stable_id(), target.stable_id()};
      // GUID 的 nil 是普通 GUID 值。目标类型只用于描述引用，不递归编译目标计划。
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      plans_.nodes[index].reference = reference;
      plans_.nodes[index].reference_target = target.id();
      return index;
    }
    if (*choice == contract_id<meta::cap::variant>()) {
      if (!schema->domain || schema->alternative_ids.size() != variant->data.count)
        return failure(errc::invalid_argument);
      caors::set<std::uint32_t> ids;
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      plans_.nodes[index].variant = &variant->ops;
      plans_.nodes[index].variant_domain = schema->domain;
      plans_.nodes[index].alternatives.reserve(variant->data.count);
      for (std::size_t i = 0; i < variant->data.count; ++i) {
        const auto id = schema->alternative_ids[i];
        if (!ids.insert(id).second)
          return failure(errc::already_exists);
        const auto native = variant->data.alternative_type(type, i);
        if (!plans_.registry.owns(native))
          return failure(errc::invalid_type);
        auto child = compile(native, depth + 1);
        if (!child)
          return child;
        plans_.nodes[index].alternatives.push_back({id, *child});
      }
      return index;
    }
    if (*choice == contract_id<meta::cap::optional>()) {
      plans_.nodes[index].nullability = detail::plan_nullability::may_be_null;
      const auto element = optional->data.value_type(type);
      if (!plans_.registry.owns(element))
        return failure(errc::invalid_type);
      auto child = compile(element, depth + 1);
      if (!child)
        return child;
      plans_.nodes[index].optional = &optional->ops;
      plans_.nodes[index].element_node = *child;
      return index;
    }
    if (*choice == contract_id<meta::cap::sequence>()) {
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      const auto element = seq->data.element_type(type);
      if (!seq->data.complete_coverage || !plans_.registry.owns(element))
        return failure(errc::unsupported);
      auto child = compile(element, depth + 1);
      if (!child)
        return child;
      plans_.nodes[index].sequence = seq;
      plans_.nodes[index].sequence_bulk = meta::cap::detail::selected_bulk(*seq);
      if (identity && identity->data.select_replace)
        plans_.nodes[index].replace_identified = identity->data.select_replace(*seq, *identity);
      plans_.nodes[index].sequence_identity = identity ? &identity->ops : nullptr;
      plans_.nodes[index].element_node = *child;
      return index;
    }
    if (*choice == contract_id<meta::cap::associative>() ||
        *choice == contract_id<meta::cap::set>()) {
      const bool mapped_container = *choice == contract_id<meta::cap::associative>();
      plans_.nodes[index].nullability = detail::plan_nullability::never_null;
      const meta::cap::detail::keyed_container_ops* keyed =
          mapped_container ? static_cast<const meta::cap::detail::keyed_container_ops*>(&map->ops)
                           : &set->ops;
      const auto key = mapped_container ? map->data.key_type(type) : set->data.key_type(type);
      const bool complete = mapped_container
                                ? map->data.owns_elements && map->data.complete_coverage
                                : set->data.owns_elements && set->data.complete_coverage;
      if (!complete || !keyed->size || !keyed->visit || !plans_.registry.owns(key))
        return failure(errc::unsupported);
      auto key_index = compile(key, depth + 1);
      if (!key_index)
        return key_index;
      if (!key_strategy(plans_.nodes[*key_index]))
        return failure(errc::unsupported);
      plans_.nodes[index].keyed = keyed;
      plans_.nodes[index].keyed_bulk = mapped_container ? meta::cap::detail::selected_bulk(*map)
                                                        : meta::cap::detail::selected_bulk(*set);
      plans_.nodes[index].key_node = *key_index;
      if (mapped_container) {
        const auto mapped = map->data.mapped_type(type);
        if (!plans_.registry.owns(mapped))
          return failure(errc::invalid_type);
        auto child = compile(mapped, depth + 1);
        if (!child)
          return child;
        plans_.nodes[index].mapped_node = *child;
      }
      return index;
    }
    // Record 由本代显式授权；借用视图和间接值须使用对应的持久化策略。
    if (!local || !policy || policy->target != type.id() || !type.stable_id() || type.is_scalar() ||
        enumeration || (seq && !seq->data.owns_elements))
      return failure(errc::unsupported);
    plans_.nodes[index].nullability = detail::plan_nullability::never_null;
    plans_.nodes[index].record_id = type.stable_id();
    plans_.nodes[index].record_version = policy->version;

    caors::set<std::string_view> names;
    caors::small_vector<meta::type, 4> declarations{type};
    while (!declarations.empty()) {
      const auto declaring = declarations.back();
      declarations.pop_back();
      for (auto base : declaring.bases() | std::views::reverse)
        declarations.push_back(base);
      for (const auto property : declaring.declared().properties()) {
        const auto source = property.name().view();
        const field* option = property.metadata().find<field>();
        const auto selection = option ? option->policy : field_policy::inherit;
        if (selection == field_policy::exclude ||
            (selection == field_policy::inherit && policy->policy == record_policy::explicit_only))
          continue;
        const auto name = option && !option->name.empty() ? std::string_view{option->name} : source;
        if (!caors::detail::is_valid_utf8(name))
          return at_field(plan_error{errc::invalid_field}, name);
        if (!names.insert(name).second)
          return at_field(plan_error{errc::duplicate_name}, name);
        const auto member =
            type.same_context_type(declaring) ? property : type.find_property(property.name());
        auto access = member.permissions();
        if (!access)
          return at_field(plan_error{access.error()}, name);
        auto child = compile(member.get_type(), depth + 1);
        if (!child)
          return at_field(std::move(child).error(), name);
        plans_.nodes[index].fields.push_back(
            {caors::string{name}, member, *access, *child, option && option->required});
      }
    }
    auto& node = plans_.nodes[index];
    std::ranges::sort(node.fields, {}, &detail::plan_field::name);
    if (construction) {
      node.construction = construction;
      const auto parameters = node.construction->parameters();
      if (node.construction->owner() != type.id() || bound_fields.size() != parameters.size())
        return failure(errc::invalid_argument);
      for (std::size_t i = 0; i < bound_fields.size(); ++i) {
        auto field =
            std::ranges::lower_bound(node.fields, bound_fields[i], {}, &detail::plan_field::name);
        if (field == node.fields.end() || field->name != bound_fields[i] ||
            field->constructor_argument)
          return at_field(plan_error{errc::invalid_field}, bound_fields[i]);
        if (field->property.get_type().id() != parameters[i].native)
          return at_field(plan_error{errc::invalid_type}, bound_fields[i]);
        node.argument_fields.push_back(static_cast<std::size_t>(field - node.fields.begin()));
        field->constructor_argument = true;
      }
      for (std::size_t i = 0; i < node.fields.size(); ++i) {
        if (!node.fields[i].constructor_argument)
          node.remaining_fields.push_back(i);
      }
    }
    return index;
  }

private:
  detail::plan_set_data& plans_;
  caors::map<std::uint64_t, std::size_t> indices_{};
};

// 图的递归边可先指向占位节点，待节点全部填充再判定透明链的最终形态。
result<void, plan_error> resolve_nullability(detail::plan_set_data& plans) {
  using state = detail::plan_nullability;
  caors::vector<std::size_t> path;
  for (std::size_t i = 0; i < plans.nodes.size(); ++i) {
    auto at = i;
    while (plans.nodes[at].nullability == state::unknown) {
      if (!plans.nodes[at].representation || path.size() >= plans.nodes.size())
        return detail::diagnostic_context{plans.nodes[at].native, plan_phase::build}.fail(
            errc::invalid_type);
      path.push_back(at);
      at = plans.nodes[at].element_node;
    }
    for (auto index : path)
      plans.nodes[index].nullability = plans.nodes[at].nullability;
    path.clear();
  }
  for (const auto& node : plans.nodes)
    if (node.optional && plans.nodes[node.element_node].nullability != state::never_null)
      return detail::diagnostic_context{node.native, plan_phase::build}.fail(errc::unsupported);
  return {};
}

template <typename Visit>
result<void, plan_error>
visit_elements(const detail::plan_set_data& plans, const detail::plan_node& node,
               const meta::const_any_ref& source, std::size_t count, Visit&& visit) {
  std::size_t visited_count = 0;
  const auto native = plans.nodes[node.element_node].native;
  std::optional<plan_error> issue;
  auto capture_element = [&](const void* data) {
    const auto i = visited_count;
    if (issue)
      return false;
    if (i == count || !data) {
      issue = detail::at_index(plan_error{errc::invalid_field}, i).reason;
      return false;
    }
    auto child = meta::detail::any_ref_access::from_erased(native, data);
    auto status = visit(i, child);
    if (!status) {
      issue = detail::at_index(std::move(status).error(), i).reason;
      return false;
    }
    ++visited_count;
    return true;
  };
  bool visited = true;
  if (node.sequence_bulk && node.sequence_bulk->walk) {
    visited = node.sequence_bulk->walk(
        source.data(), &capture_element, [](void* context, const void* value) {
          return (*static_cast<decltype(capture_element)*>(context))(value);
        });
  } else {
    for (std::size_t i = 0; i < count && visited && !issue; ++i)
      visited = meta::cap::detail::visit_sequence_element(node.sequence->ops, source.data(), i,
                                                          capture_element);
  }
  if (issue)
    return unexpected{std::move(*issue)};
  if (!visited || visited_count != count)
    return detail::at_index(plan_error{errc::invalid_field}, visited_count);
  return {};
}

template <typename Visit>
result<void, plan_error> visit_fields(const detail::plan_node& node,
                                      const meta::const_any_ref& source,
                                      caors::memory_resource* scratch_resource, Visit&& visit) {
  for (const auto& field : node.fields) {
    meta::any owned;
    meta::const_any_ref child;
    auto location = field.property.bind(source.as_const());
    if (location.borrowable_const()) {
      child = location.try_borrow_const();
    } else {
      auto read = location.read(scratch_resource);
      if (!read)
        return at_field(plan_error{errc::invalid_field}, field.name);
      owned = std::move(*read);
      child = owned.borrow_const();
    }
    auto status = visit(field, child);
    if (!status)
      return at_field(std::move(status).error(), field.name);
  }
  return {};
}

result<void, plan_error> write_native(writer& out, const detail::plan_set_data& plans,
                                      std::size_t index, const meta::const_any_ref& source,
                                      std::size_t depth, execution_options& budget);

result<caors::value, plan_error> capture_subtree(const detail::plan_set_data& plans,
                                                 std::size_t index,
                                                 const meta::const_any_ref& source,
                                                 std::size_t depth, execution_options& budget) {
  // 父节点已预留此根；收集器独立校验事件，原生遍历继续消耗同一份执行预算。
  auto limits = budget;
  ++limits.max_nodes;
  limits.max_depth -= depth - 1;
  value_writer collector{limits};
  auto status = write_native(collector.events(), plans, index, source, depth, budget);
  if (!status)
    return unexpected{std::move(status).error()};
  return collector.finish();
}

result<caors::value, plan_error> capture_logical_shape(const detail::plan_set_data& plans,
                                                       std::size_t index,
                                                       const meta::const_any_ref& source,
                                                       std::size_t depth,
                                                       execution_options& budget) {
  if (!source)
    return failure(errc::invalid_field);
  const auto& node = plans.nodes[index];
  if (node.codec)
    return detail::capture_codec(plans, index, source, depth, budget);
  if (node.owner) {
    const auto* address = node.owner->address_const(source.data());
    if (!address)
      return caors::value{};
    const auto id = node.owner->dynamic_id(source.data());
    const auto candidate = std::ranges::find_if(
        node.candidates, [&](const auto& c) { return plans.nodes[c.child].native.id() == id; });
    if (candidate == node.candidates.end())
      return failure(errc::invalid_type);
    if (depth >= budget.max_depth)
      return failure(errc::recursion_limit);
    if (!budget.max_nodes)
      return failure(std::make_error_code(std::errc::value_too_large));
    --budget.max_nodes;
    auto ref =
        meta::detail::any_ref_access::from_erased(plans.nodes[candidate->child].native, address);
    auto content = capture_subtree(plans, candidate->child, ref, depth + 1, budget);
    if (!content)
      return content;
    auto tagged =
        caors::value::tagged(caors::global_tag{candidate->tag.value()}, std::move(*content));
    if (!tagged)
      return failure(tagged.error());
    return std::move(*tagged);
  }
  if (node.reference)
    return caors::value{node.reference->ops.read(source.data())};
  if (node.variant) {
    const auto selected = node.variant->index(source.data());
    if (!selected || *selected >= node.alternatives.size())
      return failure(errc::invalid_type);
    const auto& alternative = node.alternatives[*selected];
    if (depth >= budget.max_depth)
      return detail::at_index(plan_error{errc::recursion_limit}, alternative.id);
    if (!budget.max_nodes)
      return failure(std::make_error_code(std::errc::value_too_large));
    --budget.max_nodes;
    auto ref = meta::detail::any_ref_access::from_erased(
        plans.nodes[alternative.child].native, node.variant->value_const(source.data(), *selected));
    auto child = capture_subtree(plans, alternative.child, ref, depth + 1, budget);
    if (!child)
      return detail::at_index(std::move(child).error(), alternative.id);
    auto tagged = caors::value::tagged(caors::scoped_tag{node.variant_domain, alternative.id},
                                       std::move(*child));
    if (!tagged)
      return failure(tagged.error());
    return std::move(*tagged);
  }
  if (node.enumeration) {
    const auto& b = *node.enumeration;
    const auto* e = b.data.find(b.ops.read(source.data()));
    if (!e)
      return failure(errc::not_found);
    if (e->name.view().size() > budget.max_string_bytes)
      return failure(std::make_error_code(std::errc::value_too_large));
    auto text = caors::value::text(e->name.view());
    if (!text)
      return failure(errc::invalid_argument);
    return std::move(*text);
  }
  if (node.scalar)
    return node.scalar(node.scalar_binding ? &node.scalar_binding->ops : nullptr, source, budget);
  if (node.keyed) {
    const auto count = node.keyed->size(source.data());
    if (count && depth >= budget.max_depth)
      return node.mapped_node ? detail::at_entry(plan_error{errc::recursion_limit}, 0, true)
                              : detail::at_index(plan_error{errc::recursion_limit}, 0);
    const std::size_t width = node.mapped_node ? 2 : 1;
    if (count > budget.max_container_items || count > budget.max_nodes / width)
      return failure(std::make_error_code(std::errc::value_too_large));
    budget.max_nodes -= width * count;
    caors::vector<caors::map_entry> entries(budget.scratch_resource);
    caors::vector<caors::value> elements(budget.scratch_resource);
    if (node.mapped_node)
      entries.reserve(count);
    else
      elements.reserve(count);
    std::optional<plan_error> issue;
    auto entry = [&](const void* k, const void* v) {
      const auto i = entries.size() + elements.size();
      if (i == count) {
        issue = plan_error{errc::invalid_argument};
        return false;
      }
      auto capture = [&](std::size_t child, const void* storage) {
        auto ref = meta::detail::any_ref_access::from_erased(plans.nodes[child].native, storage);
        return capture_subtree(plans, child, ref, depth + 1, budget);
      };
      auto key = capture(node.key_node, k);
      if (!key) {
        issue = node.mapped_node ? detail::at_entry(std::move(key).error(), i, true).reason
                                 : detail::at_index(std::move(key).error(), i).reason;
        return false;
      }
      if (node.mapped_node) {
        auto value = capture(*node.mapped_node, v);
        if (!value) {
          issue = detail::at_entry(std::move(value).error(), entries.size(), false).reason;
          return false;
        }
        entries.push_back({std::move(*key), std::move(*value)});
      } else {
        elements.push_back(std::move(*key));
      }
      return true;
    };
    const bool visited =
        node.keyed->visit(source.data(), &entry, [](void* fn, const void* k, const void* v) {
          return (*static_cast<decltype(entry)*>(fn))(k, v);
        });
    if (issue)
      return unexpected{std::move(*issue)};
    if (!visited || entries.size() + elements.size() != count)
      return failure(errc::invalid_argument);
    auto container = node.mapped_node ? caors::value::map(entries) : caors::value::set(elements);
    if (!container)
      return failure(container.error());
    return std::move(*container);
  }
  if (node.sequence) {
    const auto count = node.sequence->ops.size(source.data());
    if (count && depth >= budget.max_depth)
      return detail::at_index(plan_error{errc::recursion_limit}, 0);
    if (count > budget.max_nodes || count > budget.max_container_items)
      return failure(std::make_error_code(std::errc::value_too_large));
    budget.max_nodes -= count;
    const auto* identity = node.sequence_identity;
    caors::detail::sequence_draft result{identity ? caors::sequence_mode::identified
                                                  : caors::sequence_mode::positional,
                                         budget.scratch_resource};
    result.reserve(count);
    auto status = visit_elements(
        plans, node, source, count,
        [&](std::size_t i, const meta::const_any_ref& child) -> caors::result<void, plan_error> {
          auto value = capture_subtree(plans, node.element_node, child, depth + 1, budget);
          if (!value)
            return unexpected{std::move(value).error()};
          const auto id = identity ? identity->identity_at(source.data(), i) : caors::guid{};
          result.append(id) = std::move(*value);
          return {};
        });
    if (!status)
      return unexpected{std::move(status).error()};
    auto published = result.publish();
    if (!published)
      return failure(published.error());
    return std::move(*published);
  }
  return failure(errc::invalid_type);
}

result<void, plan_error> write_native(writer& out, const detail::plan_set_data& plans,
                                      std::size_t index, const meta::const_any_ref& source,
                                      std::size_t depth, execution_options& budget) {
  if (!source)
    return failure(errc::invalid_field);
  const auto& node = plans.nodes[index];
  if (node.representation) {
    auto converted = node.representation.to_representation(source, budget.scratch_resource);
    if (!converted)
      return failure(converted.error());
    return write_native(out, plans, node.element_node, converted->borrow(), depth, budget);
  }
  if (node.optional) {
    if (!node.optional->has_value(source.data())) {
      if (auto cause = out.write_null(); cause.failed())
        return failure(cause);
      return {};
    }
    auto ref = meta::detail::any_ref_access::from_erased(plans.nodes[node.element_node].native,
                                                         node.optional->value_const(source.data()));
    return write_native(out, plans, node.element_node, ref, depth, budget);
  }
  // 带契约的 Codec、带身份的集合和带标签的载荷先验证自身约束，再交付事件。
  if (!node.supports_config() || node.is_scalar() || node.enumeration || node.reference) {
    auto value = capture_logical_shape(plans, index, source, depth, budget);
    if (!value)
      return unexpected{std::move(value).error()};
    if (auto cause = detail::write_logical_value(out, *value); cause.failed())
      return failure(cause);
    return {};
  }
  const auto count = node.sequence ? node.sequence->ops.size(source.data()) : node.fields.size();
  if (count && depth >= budget.max_depth)
    return node.sequence ? detail::at_index(plan_error{errc::recursion_limit}, 0)
                         : at_field(plan_error{errc::recursion_limit}, node.fields.front().name);
  if (count > budget.max_nodes || count > budget.max_container_items)
    return failure(std::make_error_code(std::errc::value_too_large));
  budget.max_nodes -= count;
  if (node.sequence) {
    if (auto cause = out.begin_sequence(caors::sequence_mode::positional, count); cause.failed())
      return failure(cause);
    auto status = visit_elements(
        plans, node, source, count, [&](std::size_t, const meta::const_any_ref& child) {
          return write_native(out, plans, node.element_node, child, depth + 1, budget);
        });
    if (!status)
      return status;
    if (auto cause = out.end_sequence(); cause.failed())
      return failure(cause);
  } else {
    if (auto cause = out.begin_record(node.record_id.value(), count); cause.failed())
      return failure(cause);
    auto status =
        visit_fields(node, source, budget.scratch_resource,
                     [&](const detail::plan_field& field,
                         const meta::const_any_ref& child) -> result<void, plan_error> {
                       if (auto cause = out.field(field.name); cause.failed())
                         return failure(cause);
                       return write_native(out, plans, field.child, child, depth + 1, budget);
                     });
    if (!status)
      return status;
    if (auto cause = out.end_record(); cause.failed())
      return failure(cause);
  }
  return {};
}

} // namespace

result<caors::value, plan_error> detail::capture_codec_child(const plan_set_data& plans,
                                                             std::size_t index, const void* source,
                                                             std::size_t depth,
                                                             execution_options& budget) {
  auto ref = meta::detail::any_ref_access::from_erased(plans.nodes[index].native, source);
  return capture_subtree(plans, index, ref, depth, budget);
}

unexpected<plan_error> detail::at_index(plan_error reason, std::size_t index) {
  char digits[std::numeric_limits<std::size_t>::digits10 + 2];
  const auto end = std::to_chars(std::begin(digits), std::end(digits), index).ptr;
  reason.path.insert(reason.path.begin(), caors::string{digits, end});
  return unexpected{std::move(reason)};
}

unexpected<plan_error> detail::at_entry(plan_error reason, std::size_t index, bool key) {
  reason.path.emplace(reason.path.begin(), key ? "key" : "value");
  return at_index(std::move(reason), index);
}

meta::type plan::root_type() const noexcept { return data_->nodes[index_].native; }

error plan_set_builder::add_root(meta::type type, plan_operation operations) {
  if (!registry_.owns(type))
    return errc::invalid_type;
  if (static_cast<unsigned>(operations) == 0 || (static_cast<unsigned>(operations) & ~15U))
    return errc::invalid_argument;
  for (auto& [root, requested] : roots_) {
    if (root.id() == type.id()) {
      requested = requested | operations;
      return {};
    }
  }
  roots_.emplace_back(std::move(type), operations);
  return {};
}

result<plan_set_ref, plan_error> plan_set_builder::build() const {
  if (!registry_)
    return unexpected{plan_error{.cause = errc::invalid_argument, .phase = plan_phase::build}};
  auto plans = std::make_shared<detail::plan_set_data>();
  plans->registry = registry_;
  plan_compiler compiler{*plans};
  for (const auto& [root, requested] : roots_) {
    auto index = compiler.compile(root, 1);
    if (!index)
      return unexpected{std::move(index).error()};
    auto checked = detail::qualify_operations(*plans, *index, requested);
    if (!checked)
      return detail::diagnostic_context{root, plan_phase::build}.fail(std::move(checked).error());
    plans->roots.emplace(root.id().value(), std::pair{*index, requested});
  }
  if (auto status = resolve_nullability(*plans); !status)
    return unexpected{std::move(status).error()};
  for (const auto& root : plans->roots) {
    const auto index = root.second.first;
    auto format = detail::compile_format(*plans, index);
    if (!format)
      return detail::diagnostic_context{plans->nodes[index].native, plan_phase::build}.fail(
          format.error().cause);
    plans->formats.emplace(index, std::move(*format));
  }
  return plan_set_ref{std::move(plans)};
}

result<plan, plan_error> plan_set_ref::find(meta::type type) const {
  if (!data_ || !data_->registry.owns(type))
    return failure(errc::invalid_type);
  const auto found = data_->roots.find(type.id().value());
  if (found == data_->roots.end())
    return failure(errc::not_found);
  return plan{data_.get(), found->second.first, found->second.second};
}

error plan::prepare_capture(const meta::const_any_ref& root, execution_options& limits) const {
  if (!permits(plan_operation::capture))
    return errc::unsupported;
  if (!root || !data_->registry.owns(root.get_type()) ||
      root.get_type().id() != data_->nodes[index_].native.id())
    return errc::invalid_type;
  if (limits.max_depth > 256)
    return errc::invalid_argument;
  if (!limits.max_depth)
    return errc::recursion_limit;
  if (!limits.max_nodes)
    return std::make_error_code(std::errc::value_too_large);
  --limits.max_nodes;
  return {};
}

result<void, plan_error> plan::write(writer& output, meta::const_any_ref root,
                                     execution_options options) const {
  const detail::diagnostic_context context{root_type(), plan_phase::capture};
  if (auto status = prepare_capture(root, options); status.failed())
    return context.fail(status);
  return context.finish(write_native(output, *data_, index_, root, 1, options));
}

result<caors::value, plan_error> plan::capture(meta::const_any_ref root,
                                               execution_options limits) const {
  const detail::diagnostic_context context{root_type(), plan_phase::capture};
  value_writer output{limits};
  auto status = write(output.events(), root, limits);
  if (!status)
    return context.fail(std::move(status).error());
  return context.finish(output.finish());
}

} // namespace caors::serialization

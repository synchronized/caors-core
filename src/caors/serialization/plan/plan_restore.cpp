// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../base/utf8.h"
#include "../detail/validate_codec_schema.h"
#include "caors/meta/cap/sequence_identity.h"
#include "caors/serialization/error.h"
#include "plan_set_data.h"

#include <algorithm>
#include <charconv>
#include <limits>

namespace caors::serialization {
namespace {

using detail::plan_node;
using detail::plan_set_data;
using status = result<void, plan_error>;

unexpected<plan_error> failure(error cause) { return unexpected{plan_error{cause}}; }

unexpected<plan_error> at_field(plan_error reason, std::string_view name) {
  reason.path.emplace(reason.path.begin(), name);
  return unexpected{std::move(reason)};
}

bool can_construct(const plan_node& node) {
  return node.storage && node.native_ops && node.native_ops->value_construct;
}

bool scalar_writable(const plan_node& node) {
  const auto* ops = node.scalar_binding ? &node.scalar_binding->ops : nullptr;
  if (!ops)
    return node.scalar_kind == caors::value_kind::guid;
  using enum meta::cap::scalar_kind;
  switch (ops->kind) {
  case boolean:
    return ops->from_bool != nullptr;
  case character:
  case string:
    return ops->from_string != nullptr;
  case signed_integer:
    return ops->accept_i64 && ops->from_i64;
  case unsigned_integer:
    return ops->accept_u64 && ops->from_u64;
  case floating_point:
    return ops->holds<float>() ? ops->from_f32 != nullptr : ops->from_f64 != nullptr;
  case none:
    return false;
  }
  return false;
}

status qualify(const plan_set_data& plans, std::size_t index, caors::vector<unsigned>& seen,
               std::size_t depth, plan_operation operation) {
  const auto bit = static_cast<unsigned>(operation);
  if (seen[index] & bit)
    return {};
  if (depth > 256)
    return failure(errc::recursion_limit);
  seen[index] |= bit;
  const auto& node = plans.nodes[index];
  const bool construct = operation == plan_operation::construct;
  if (construct && !node.storage)
    return failure(errc::unsupported);
  if (node.codec) {
    if ((operation == plan_operation::capture && !node.codec.can_write()) ||
        (construct && !node.codec.can_construct()) ||
        (operation == plan_operation::restore_into && !node.codec.can_restore_into()))
      return failure(errc::unsupported);
    if (!(static_cast<unsigned>(node.codec_field_operations) & bit))
      return {};
    for (const auto& dep : node.codec_children) {
      auto checked =
          qualify(plans, dep.child, seen, depth + 1,
                  operation == plan_operation::capture ? operation : plan_operation::construct);
      if (!checked)
        return checked;
    }
    return {};
  }
  if (node.representation) {
    if (operation == plan_operation::capture) {
      if (!node.representation.can_encode())
        return failure(errc::unsupported);
      return qualify(plans, node.element_node, seen, depth + 1, operation);
    }
    if (!node.representation.can_decode())
      return failure(errc::unsupported);
    if (operation == plan_operation::restore_into) {
      const auto* native = node.native_ops;
      if (!native || (!native->copy_assign && !native->move_assign))
        return failure(errc::unsupported);
    }
    return qualify(plans, node.element_node, seen, depth + 1, plan_operation::construct);
  }
  if (construct && !node.construction && !can_construct(node))
    return failure(errc::unsupported);
  if (node.owner) {
    const bool capture = operation == plan_operation::capture;
    if (!capture && (!node.owner->reset || !node.owner->install || !node.owner->address ||
                     !can_construct(node)))
      return failure(errc::unsupported);
    for (const auto& c : node.candidates) {
      auto checked = qualify(plans, c.child, seen, depth + 1,
                             capture ? plan_operation::capture : plan_operation::restore_into);
      if (!checked)
        return checked;
    }
    return {};
  }
  if (node.enumeration) {
    if (operation != plan_operation::capture && !node.enumeration->ops.write)
      return failure(errc::unsupported);
    return {};
  }
  if (node.is_scalar()) {
    const bool supported =
        operation == plan_operation::capture ? node.scalar != nullptr : scalar_writable(node);
    if (!supported)
      return failure(errc::unsupported);
    return {};
  }
  if (node.reference) {
    if (operation != plan_operation::capture && !node.reference->ops.write)
      return failure(errc::unsupported);
    return {};
  }
  if (node.variant) {
    if (operation != plan_operation::capture && !node.variant->emplace)
      return failure(errc::unsupported);
    for (const auto& alt : node.alternatives) {
      auto ok =
          qualify(plans, alt.child, seen, depth + 1,
                  operation == plan_operation::capture ? operation : plan_operation::construct);
      if (!ok)
        return detail::at_index(std::move(ok).error(), alt.id);
    }
    return {};
  }
  if (node.optional) {
    if (operation != plan_operation::capture && (!node.optional->reset || !node.optional->emplace))
      return failure(errc::unsupported);
    return qualify(plans, node.element_node, seen, depth + 1,
                   operation == plan_operation::capture ? operation : plan_operation::construct);
  }
  if (node.keyed) {
    if (operation != plan_operation::capture &&
        (!node.keyed_bulk || !node.keyed_bulk->can_replace()))
      return failure(errc::unsupported);
    const auto child_op =
        operation == plan_operation::capture ? operation : plan_operation::construct;
    auto key = qualify(plans, node.key_node, seen, depth + 1, child_op);
    if (!key || !node.mapped_node)
      return key;
    return qualify(plans, *node.mapped_node, seen, depth + 1, child_op);
  }
  if (node.sequence) {
    if (operation != plan_operation::capture) {
      const auto& ops = node.sequence->ops;
      const auto* storage = node.sequence_bulk;
      if (node.sequence_identity) {
        if (!node.replace_identified && !(node.sequence_identity->insert && ops.erase))
          return failure(errc::unsupported);
      } else if (!(storage && storage->replace) && !(ops.insert && ops.erase)) {
        const auto* element = plans.nodes[node.element_node].native_ops;
        const bool assignable = element && (element->copy_assign || element->move_assign);
        if (node.sequence->data.fixed_extent == meta::cap::dynamic_sequence_size ||
            !(ops.write_proxy || (ops.element && assignable)))
          return failure(errc::unsupported);
      }
    }
    return qualify(plans, node.element_node, seen, depth + 1,
                   operation == plan_operation::capture ? operation : plan_operation::construct);
  }
  for (const auto& field : node.fields) {
    const auto& child = plans.nodes[field.child];
    const auto* storage = child.storage;
    auto child_operation = plan_operation::restore_into;
    const auto& access = field.access;
    if (operation == plan_operation::capture) {
      if (!access.readable && !access.borrow_const)
        return at_field(plan_error{errc::unsupported}, field.name);
      child_operation = plan_operation::capture;
    } else if (construct && field.constructor_argument) {
      child_operation = plan_operation::construct;
    } else if (detail::constructs_for_field(child, field.access)) {
      child_operation = plan_operation::construct;
    } else if (access.has_setter || !access.borrow) {
      if ((!access.copy_write && !access.move_write) || !storage ||
          (child.complete_value() ? !can_construct(child) : !access.readable))
        return at_field(plan_error{errc::unsupported}, field.name);
    }
    auto checked = qualify(plans, field.child, seen, depth + 1, child_operation);
    if (!checked)
      return at_field(std::move(checked).error(), field.name);
  }
  return {};
}

// 非空目标使用同一个名称表完成写入；预检只读取输入。
error assign_enumeration(const meta::cap::binding<meta::cap::enumeration>& b, reader_node input,
                         void* dest, const execution_options& options) {
  const auto text = input.string();
  if (!text)
    return errc::invalid_type;
  if (text->size() > options.max_string_bytes)
    return std::make_error_code(std::errc::value_too_large);
  const auto* e = b.data.find(std::string_view{*text});
  if (!e)
    return errc::not_found;
  if (dest && (!b.ops.write || !b.ops.write(dest, e->value, b.data)))
    return errc::invalid_argument;
  return {};
}

// dest 为空时只验证，数值范围与写入使用同一份原生操作表。
error scalar_value(const plan_node& node, reader_node input, void* dest,
                   const execution_options& options) {
  const auto id = node.native.id();
  if (!node.scalar_binding) {
    const auto* guid = input.get_if<caors::guid>();
    if (!guid)
      return errc::invalid_type;
    if (dest)
      *static_cast<caors::guid*>(dest) = *guid;
    return {};
  }
  const auto& ops = node.scalar_binding->ops;
  using enum meta::cap::scalar_kind;
  switch (ops.kind) {
  case floating_point: {
    auto assign = [&]<typename T>() -> error {
      const auto* v = input.get_if<T>();
      if (!v)
        return errc::invalid_type;
      if (dest && !ops.writer<T>()(dest, *v))
        return errc::invalid_argument;
      return {};
    };
    return ops.holds<float>() ? assign.template operator()<float>()
                              : assign.template operator()<double>();
  }
  case boolean: {
    auto v = input.get_if<bool>();
    if (!v)
      return errc::invalid_type;
    if (dest && !ops.from_bool(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case signed_integer: {
    auto v = input.get_if<std::int64_t>();
    if (!v)
      return errc::invalid_type;
    if (!ops.accept_i64(*v))
      return std::make_error_code(std::errc::result_out_of_range);
    if (dest && !ops.from_i64(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case unsigned_integer: {
    auto v = input.get_if<std::uint64_t>();
    if (!v)
      return errc::invalid_type;
    if (!ops.accept_u64(*v))
      return std::make_error_code(std::errc::result_out_of_range);
    if (dest && !ops.from_u64(dest, *v))
      return errc::invalid_argument;
    return {};
  }
  case character:
  case string: {
    const auto text = input.string();
    if (!text)
      return errc::invalid_type;
    if (text->size() > options.max_string_bytes)
      return std::make_error_code(std::errc::value_too_large);
    if (ops.kind == character && text->size() != 1)
      return errc::invalid_argument;
    if (id == type_id_of<caors::string_name>()) {
      if (!options.allow_intern) {
        if (!caors::string_name::find(*text))
          return errc::not_found;
      } else if (dest) {
        // 预检不驻留。实际写入前保留额度错误，并继续使用注册代选择的标量绑定。
        auto name = caors::string_name::try_intern(*text);
        if (!name)
          return name.error();
      }
    }
    if (dest && !ops.from_string(dest, *text)) {
      return errc::invalid_argument;
    }
    return {};
  }
  default:
    return errc::unsupported;
  }
}

result<std::size_t, plan_error> tagged_index(const plan_node& node,
                                             std::optional<caors::value_tag> tagged) {
  if (!tagged)
    return failure(errc::invalid_type);
  const auto* tag = std::get_if<caors::scoped_tag>(&*tagged);
  if (!tag || tag->domain != node.variant_domain)
    return failure(errc::invalid_type);
  const auto at = std::ranges::find(node.alternatives, tag->id, &detail::plan_alternative::id);
  if (at == node.alternatives.end())
    return detail::at_index(plan_error{errc::not_found}, tag->id);
  return static_cast<std::size_t>(at - node.alternatives.begin());
}

const detail::plan_owned_candidate* owned_candidate(const plan_node& node,
                                                    std::optional<caors::value_tag> tagged) {
  if (!tagged)
    return nullptr;
  const auto* tag = std::get_if<caors::global_tag>(&*tagged);
  if (!tag)
    return nullptr;
  const auto found = std::ranges::find(node.candidates, stable_type_id{tag->id},
                                       &detail::plan_owned_candidate::tag);
  return found == node.candidates.end() ? nullptr : &*found;
}

// 路径只借用当前遍历中的名称，命中引用时才复制到结果资源。
struct reference_scan {
  using step = std::variant<std::string_view, std::size_t>;
  caors::vector<step> path;
  caors::vector<reference_occurrence> hits;

  explicit reference_scan(const execution_options& options)
      : path(caors::allocator<step>{options.scratch_resource}),
        hits(caors::allocator<reference_occurrence>{options.result_resource}) {}

  void record(caors::guid id, const plan_node& node) {
    caors::vector<caors::string> location{hits.get_allocator()};
    location.reserve(path.size());
    for (const auto& part : path) {
      if (const auto* name = std::get_if<std::string_view>(&part)) {
        location.emplace_back(*name);
      } else {
        char digits[std::numeric_limits<std::size_t>::digits10 + 2];
        const auto end =
            std::to_chars(std::begin(digits), std::end(digits), std::get<std::size_t>(part)).ptr;
        location.emplace_back(digits, end);
      }
    }
    hits.push_back({id, node.reference->data.domain, node.reference_target, std::move(location)});
  }
};

status preflight(const plan_set_data& plans, std::size_t index, reader_node input,
                 const execution_options& options, std::size_t depth, std::size_t& remaining,
                 bool construct, reference_scan* scan = nullptr) {
  if (depth > options.max_depth)
    return failure(errc::recursion_limit);
  if (!remaining)
    return failure(std::make_error_code(std::errc::value_too_large));
  const auto& node = plans.nodes[index];
  auto child = [&](std::size_t child_index, reader_node value, bool build,
                   reference_scan::step step, std::string_view suffix = {}) {
    if (!scan)
      return preflight(plans, child_index, value, options, depth + 1, remaining, build);
    const auto parent_size = scan->path.size();
    scan->path.push_back(step);
    if (!suffix.empty())
      scan->path.emplace_back(suffix);
    auto checked = preflight(plans, child_index, value, options, depth + 1, remaining, build, scan);
    scan->path.resize(parent_size);
    return checked;
  };
  if (node.codec) {
    const auto& fields = node.codec_reference_fields;
    if (scan && !fields)
      return failure(errc::unsupported);
    if (!node.codec.nullable() && input.kind() == caors::value_kind::null)
      return failure(errc::invalid_type);
    if (scan && !fields->empty() && input.kind() != caors::value_kind::null) {
      if (input.kind() != caors::value_kind::record)
        return failure(errc::invalid_type);
      --remaining;
      const auto count = *input.size();
      if (count > options.max_container_items || count > remaining)
        return failure(std::make_error_code(std::errc::value_too_large));
      // 每个字段只走一种遍历，未委托的载荷也计入同一次扫描的预算。
      for (std::size_t i = 0; i < count; ++i) {
        const auto name = *input.field_name(i);
        if (name.size() > options.max_string_bytes)
          return failure(std::make_error_code(std::errc::value_too_large));
        if (!caors::detail::is_valid_utf8(name))
          return failure(errc::invalid_argument);
        const auto field = fields->find(name);
        const auto value = *input.at(i);
        auto checked = field == fields->end()
                           ? detail::check_codec_input(value, options, depth + 1, remaining)
                           : child(field->second, value, false, name);
        if (!checked)
          return at_field(std::move(checked).error(), name);
      }
    } else {
      auto checked = detail::check_codec_input(input, options, depth, remaining);
      if (!checked)
        return checked;
    }
    if (!node.codec.schema())
      return {};
    auto value = input.materialize();
    if (!value)
      return failure(value.error());
    return detail::validate_codec_schema(*node.codec.schema(), *value,
                                         detail::format_limits(options));
  }
  if (node.representation)
    return preflight(plans, node.element_node, input, options, depth, remaining, true, scan);
  if (node.optional && input.kind() != caors::value_kind::null)
    return preflight(plans, node.element_node, input, options, depth, remaining, true, scan);
  --remaining;
  if (node.owner) {
    if (input.kind() == caors::value_kind::null)
      return {};
    auto tagged = input.tag();
    auto* candidate = owned_candidate(node, tagged);
    if (!candidate)
      return failure(errc::invalid_type);
    return child(candidate->child, *input.content(), false, "$value");
  }
  if (node.reference) {
    const auto* id = input.get_if<caors::guid>();
    if (!id)
      return failure(errc::invalid_type);
    if (scan && *id)
      scan->record(*id, node);
    return {};
  }
  if (node.variant) {
    const auto tagged = input.tag();
    auto selected = tagged_index(node, tagged);
    if (!selected)
      return unexpected{std::move(selected).error()};
    const auto& alt = node.alternatives[*selected];
    auto checked = child(alt.child, *input.content(), true, static_cast<std::size_t>(alt.id));
    if (!checked)
      return detail::at_index(std::move(checked).error(), alt.id);
    return {};
  }
  if (node.optional)
    return {};
  if (node.enumeration) {
    if (auto cause = assign_enumeration(*node.enumeration, input, nullptr, options); cause.failed())
      return failure(cause);
    return {};
  }
  if (node.is_scalar()) {
    if (scan) {
      if (input.kind() != node.scalar_kind)
        return failure(errc::invalid_type);
      if (auto text = input.string(); text && text->size() > options.max_string_bytes)
        return failure(std::make_error_code(std::errc::value_too_large));
      return {};
    }
    if (auto cause = scalar_value(node, input, nullptr, options); cause.failed())
      return failure(cause);
    return {};
  }
  if (node.keyed) {
    if (!node.mapped_node) {
      if (input.kind() != caors::value_kind::set)
        return failure(errc::invalid_type);
      if (*input.size() > options.max_container_items || *input.size() > remaining)
        return failure(std::make_error_code(std::errc::value_too_large));
      for (std::size_t i = 0; i < *input.size(); ++i) {
        auto checked = child(node.key_node, *input.at(i), true, i);
        if (!checked)
          return detail::at_index(std::move(checked).error(), i);
      }
      return {};
    }
    if (input.kind() != caors::value_kind::map)
      return failure(errc::invalid_type);
    if (*input.size() > options.max_container_items || *input.size() > remaining / 2)
      return failure(std::make_error_code(std::errc::value_too_large));
    for (std::size_t i = 0; i < *input.size(); ++i) {
      const auto content = *input.at(i);
      auto key = child(node.key_node, *input.key_at(i), true, i, "key");
      if (!key)
        return detail::at_entry(std::move(key).error(), i, true);
      auto checked = child(*node.mapped_node, content, true, i, "value");
      if (!checked)
        return detail::at_entry(std::move(checked).error(), i, false);
    }
    return {};
  }
  if (node.sequence) {
    const auto mode = node.sequence_identity ? caors::sequence_mode::identified
                                             : caors::sequence_mode::positional;
    if (input.sequence_mode() != mode)
      return failure(errc::invalid_type);
    const auto count = *input.size();
    if (node.sequence->data.fixed_extent != meta::cap::dynamic_sequence_size &&
        count != node.sequence->data.fixed_extent)
      return failure(errc::invalid_argument);
    if (count > options.max_container_items || count > remaining)
      return failure(std::make_error_code(std::errc::value_too_large));
    for (std::size_t i = 0; i < count; ++i) {
      auto checked = child(node.element_node, *input.at(i), true, i);
      if (!checked)
        return detail::at_index(std::move(checked).error(), i);
    }
    return {};
  }
  if (input.record_type() != node.record_id.value())
    return failure(errc::invalid_type);
  if (*input.size() > options.max_container_items)
    return failure(std::make_error_code(std::errc::value_too_large));
  // 计划字段和不可变记录都按逻辑名称排序。合并扫描无需临时表，也不会触发原生访问器。
  std::size_t incoming = 0;
  const auto end = *input.size();
  for (const auto& field : node.fields) {
    while (incoming != end && *input.field_name(incoming) < field.name) {
      if (!options.ignore_unknown_fields)
        return at_field(plan_error{errc::invalid_field}, *input.field_name(incoming));
      ++incoming;
    }
    if (incoming == end || *input.field_name(incoming) != field.name) {
      if (field.required || (!scan && construct && field.constructor_argument))
        return at_field(plan_error{errc::not_found}, field.name);
      continue;
    }
    auto checked = child(field.child, *input.at(incoming), construct && field.constructor_argument,
                         std::string_view{field.name});
    if (!checked)
      return at_field(std::move(checked).error(), field.name);
    ++incoming;
  }
  if (incoming != end && !options.ignore_unknown_fields)
    return at_field(plan_error{errc::invalid_field}, *input.field_name(incoming));
  return {};
}

// 同一次恢复的兄弟 Codec 共用委托额度。已扣除的子树把自己的额度交给后代。
struct read_execution : execution_options {
  std::size_t& child_nodes;
};

result<meta::any, plan_error> construct_node(const plan_set_data& data, std::size_t index,
                                             reader_node input, const read_execution& options);

class field_input final : public codec_read_context {
public:
  field_input(const plan_set_data& plans, const plan_node& node, reader_node input,
              const read_execution& options)
      : plans_(plans), node_(node), input_(input), options_(options) {}
  std::optional<plan_error> issue;

private:
  result<meta::any> construct_dynamic_field(std::string_view name, caors::guid type) override {
    if (issue)
      return unexpected{issue->cause};
    if (type) {
      for (const auto& dep : node_.codec_children) {
        if (dep.registered_id.value() == type)
          return construct_selected(name, dep.child);
      }
    }
    return reject(name, plan_error{type ? errc::unsupported : errc::invalid_type});
  }
  result<meta::any> construct(std::string_view name, type_id id) override {
    if (issue)
      return unexpected{issue->cause};
    auto index = detail::codec_child(plans_, node_, id);
    if (!index)
      return reject(name, plan_error{errc::unsupported});
    return construct_selected(name, *index);
  }
  result<meta::any> construct_selected(std::string_view name, std::size_t index) {
    auto value = construct_value(name, index);
    if (value)
      return std::move(*value);
    return reject(name, std::move(value).error());
  }
  result<meta::any> reject(std::string_view name, plan_error failure) {
    issue = std::move(failure);
    issue->path.emplace(issue->path.begin(), name);
    return unexpected{issue->cause};
  }
  result<meta::any, plan_error> construct_value(std::string_view name, std::size_t index) {
    auto field = input_.find(name);
    if (!field)
      return failure(errc::not_found);
    auto child_options = static_cast<const execution_options&>(options_);
    if (child_options.max_depth <= 1)
      return failure(errc::recursion_limit);
    --child_options.max_depth;
    const auto before = options_.child_nodes;
    auto checked = preflight(plans_, index, *field, child_options, 1, options_.child_nodes, true);
    if (!checked)
      return unexpected{std::move(checked).error()};
    child_options.max_nodes = before - options_.child_nodes;
    auto descendants = child_options.max_nodes - 1;
    return construct_node(plans_, index, *field, {child_options, descendants});
  }
  const plan_set_data& plans_;
  const plan_node& node_;
  reader_node input_;
  const read_execution& options_;
};

// 占位完成后才保存 Any 内部地址，确保小对象也能跨所有候选的构造稳定存活。
struct native_candidates {
  native_candidates(std::size_t count, caors::memory_resource* resource)
      : values(caors::allocator<meta::any>{resource}),
        addresses(caors::allocator<void*>{resource}) {
    values.reserve(count);
    addresses.reserve(count);
  }
  void append(meta::any value) {
    values.push_back(std::move(value));
    addresses.push_back(values.back().data());
  }
  caors::vector<meta::any> values;
  caors::vector<void*> addresses;
};

status restore(const plan_set_data& plans, std::size_t index, const meta::any_ref& target,
               reader_node input, const read_execution& options, bool after_constructor = false) {
  const auto& node = plans.nodes[index];
  if (!target.data())
    return failure(errc::invalid_field);
  if (node.codec) {
    auto view = node.codec.bind<meta::cap::access::read_write>(target);
    if (!view)
      return failure(view.error());
    field_input context{plans, node, input, options};
    auto cause = view->restore_into(input, &context);
    if (context.issue)
      return unexpected{std::move(*context.issue)};
    if (cause.failed())
      return failure(cause);
    return {};
  }
  if (node.representation) {
    auto candidate = construct_node(plans, index, input, options);
    if (!candidate)
      return unexpected{std::move(candidate).error()};
    const auto* native = node.native_ops;
    if (!native)
      return failure(errc::unsupported);
    const bool installed =
        native->move_assign
            ? native->move_assign(target.data(), candidate->data())
            : native->copy_assign && native->copy_assign(target.data(), candidate->data());
    if (!installed)
      return failure(errc::invalid_field);
    return {};
  }
  if (node.owner) {
    if (input.kind() == caors::value_kind::null) {
      node.owner->reset(target.data());
      return {};
    }
    auto tagged = input.tag();
    auto* candidate = owned_candidate(node, tagged);
    if (!candidate)
      return failure(errc::invalid_type);
    auto owner = meta::make_any(std::allocator_arg, options.scratch_resource, node.native);
    if (!owner)
      return failure(errc::invalid_type);
    candidate->factory->create(owner.data());
    const auto& actual = plans.nodes[candidate->child].native;
    if (node.owner->dynamic_id(owner.data()) != actual.id())
      return failure(errc::invalid_type);
    auto object =
        meta::detail::any_ref_access::from_erased(actual, node.owner->address(owner.data()));
    auto written = restore(plans, candidate->child, object, *input.content(), options);
    if (!written)
      return written;
    node.owner->install(target.data(), owner.data());
    return {};
  }
  if (node.reference) {
    const auto* id = input.get_if<caors::guid>();
    if (!id)
      return failure(errc::invalid_type);
    if (!node.reference->ops.write(target.data(), *id))
      return failure(errc::invalid_field);
    return {};
  }
  if (node.variant) {
    const auto tagged = input.tag();
    auto selected = tagged_index(node, tagged);
    if (!selected)
      return unexpected{std::move(selected).error()};
    const auto& alt = node.alternatives[*selected];
    auto candidate = construct_node(plans, alt.child, *input.content(), options);
    if (!candidate)
      return detail::at_index(std::move(candidate).error(), alt.id);
    if (!node.variant->emplace(target.data(), *selected, candidate->data()))
      return detail::at_index(plan_error{errc::invalid_field}, alt.id);
    return {};
  }
  if (node.optional) {
    if (input.kind() == caors::value_kind::null) {
      if (!node.optional->reset(target.data()))
        return failure(errc::invalid_field);
      return {};
    }
    auto candidate = construct_node(plans, node.element_node, input, options);
    if (!candidate)
      return unexpected{std::move(candidate).error()};
    if (!node.optional->emplace(target.data(), candidate->data()))
      return failure(errc::invalid_field);
    return {};
  }
  if (node.enumeration) {
    if (auto cause = assign_enumeration(*node.enumeration, input, target.data(), options);
        cause.failed())
      return failure(cause);
    return {};
  }
  if (node.is_scalar()) {
    if (auto cause = scalar_value(node, input, target.data(), options); cause.failed())
      return failure(cause);
    return {};
  }
  if (node.keyed) {
    const auto count = *input.size();
    native_candidates keys(count, options.scratch_resource);
    for (std::size_t i = 0; i < count; ++i) {
      const auto element = node.mapped_node ? input.key_at(i) : input.at(i);
      auto key = construct_node(plans, node.key_node, *element, options);
      if (!key)
        return node.mapped_node ? detail::at_entry(std::move(key).error(), i, true)
                                : detail::at_index(std::move(key).error(), i);
      keys.append(std::move(*key));
    }
    // 不同逻辑键在宿主上可能等价，先用目标的比较策略检查，再调用映射值的工厂。
    const auto conflict =
        node.keyed_bulk->first_duplicate(target.data(), keys.addresses, options.scratch_resource);
    if (conflict < count)
      return node.mapped_node ? detail::at_entry(plan_error{errc::already_exists}, conflict, true)
                              : detail::at_index(plan_error{errc::already_exists}, conflict);
    native_candidates mapped(node.mapped_node ? count : 0, options.scratch_resource);
    if (node.mapped_node) {
      for (std::size_t i = 0; i < count; ++i) {
        auto value = construct_node(plans, *node.mapped_node, *input.at(i), options);
        if (!value)
          return detail::at_entry(std::move(value).error(), i, false);
        mapped.append(std::move(*value));
      }
    }
    if (!node.keyed_bulk->replace(target.data(), keys.addresses, mapped.addresses))
      return failure(errc::invalid_field);
    return {};
  }
  if (node.sequence) {
    const auto count = *input.size();
    native_candidates candidates(count, options.scratch_resource);
    for (std::size_t i = 0; i < count; ++i) {
      auto built = construct_node(plans, node.element_node, *input.at(i), options);
      if (!built)
        return detail::at_index(std::move(built).error(), i);
      candidates.append(std::move(*built));
    }
    if (node.replace_identified) {
      caors::vector<caors::guid> ids{caors::allocator<caors::guid>{options.scratch_resource}};
      ids.reserve(count);
      for (std::size_t i = 0; i < count; ++i)
        ids.push_back(*input.identity_at(i));
      if (!node.replace_identified(target.data(), ids, candidates.addresses))
        return failure(errc::invalid_field);
      return {};
    }
    if (!node.sequence_identity && node.sequence_bulk && node.sequence_bulk->replace) {
      if (!node.sequence_bulk->replace(target.data(), candidates.addresses))
        return failure(errc::invalid_field);
      return {};
    }
    auto view = target.capability<meta::cap::sequence, meta::cap::access::read_write>();
    if (!view)
      return failure(errc::invalid_field);
    const bool resizable =
        node.sequence_identity || (node.sequence->ops.insert && node.sequence->ops.erase);
    if (resizable) {
      for (auto n = view->size(); n; --n)
        if (!view->erase(n - 1))
          return failure(errc::invalid_field);
    } else if (view->size() != count) {
      return failure(errc::invalid_argument);
    }
    if (node.sequence_identity) {
      auto identity =
          target.capability<meta::cap::sequence_identity, meta::cap::access::read_write>();
      if (!identity)
        return failure(errc::invalid_field);
      for (std::size_t i = 0; i < count; ++i)
        if (!identity->insert(i, *input.identity_at(i), std::move(candidates.values[i])))
          return detail::at_index(plan_error{errc::invalid_field}, i);
      return {};
    }
    for (std::size_t i = 0; i < count; ++i) {
      auto& value = candidates.values[i];
      if (!(resizable ? view->insert(i, std::move(value))
                      : bool(view->at(i).set(std::move(value)))))
        return detail::at_index(plan_error{errc::invalid_field}, i);
    }
    return {};
  }
  std::size_t incoming = 0;
  const auto size = *input.size();
  const std::size_t count = after_constructor ? node.remaining_fields.size() : node.fields.size();
  for (std::size_t i = 0; i < count; ++i) {
    const auto& field = node.fields[after_constructor ? node.remaining_fields[i] : i];
    while (incoming < size && *input.field_name(incoming) < field.name)
      ++incoming;
    if (incoming == size || *input.field_name(incoming) != field.name)
      continue;
    const auto value = *input.at(incoming++);
    auto location = field.property.bind(target);
    if (detail::constructs_for_field(plans.nodes[field.child], field.access)) {
      auto candidate = construct_node(plans, field.child, value, options);
      if (!candidate)
        return at_field(std::move(candidate).error(), field.name);
      if (!location.set(std::move(*candidate)))
        return at_field(plan_error{errc::invalid_field}, field.name);
      continue;
    }
    meta::any candidate;
    meta::any_ref child;
    if (!field.access.has_setter && location.borrowable()) {
      child = location.try_borrow();
    } else {
      if (plans.nodes[field.child].complete_value()) {
        candidate =
            meta::make_any(std::allocator_arg, options.result_resource, location.get_type());
      } else {
        auto read = location.read(options.result_resource);
        if (!read)
          return at_field(plan_error{errc::invalid_field}, field.name);
        candidate = std::move(*read);
      }
      child = candidate.borrow();
    }
    auto restored = restore(plans, field.child, child, value, options);
    if (!restored)
      return at_field(std::move(restored).error(), field.name);
    if (candidate) {
      if (!location.set(std::move(candidate)))
        return at_field(plan_error{errc::invalid_field}, field.name);
    }
  }
  return {};
}

// 参数容器只借用暂存资源；子对象可能被移动进最终结果，必须使用结果资源。
result<meta::any, plan_error> construct_node(const plan_set_data& data, std::size_t index,
                                             reader_node input, const read_execution& options) {
  const auto& node = data.nodes[index];
  if (node.codec) {
    field_input context{data, node, input, options};
    auto value = node.codec.construct(input, options.result_resource, &context);
    if (context.issue)
      return unexpected{std::move(*context.issue)};
    if (!value)
      return failure(value.error());
    return std::move(*value);
  }
  if (node.representation) {
    auto encoded = construct_node(data, node.element_node, input, options);
    if (!encoded)
      return unexpected{std::move(encoded).error()};
    auto decoded =
        node.representation.from_representation(encoded->borrow(), options.result_resource);
    if (!decoded)
      return failure(decoded.error());
    return std::move(*decoded);
  }
  meta::any candidate;
  if (node.construction) {
    caors::vector<meta::any> arguments{caors::allocator<meta::any>{options.scratch_resource}};
    arguments.reserve(node.argument_fields.size());
    for (const auto i : node.argument_fields) {
      const auto& field = node.fields[i];
      auto argument = construct_node(data, field.child, *input.find(field.name), options);
      if (!argument)
        return at_field(std::move(argument).error(), field.name);
      arguments.push_back(std::move(*argument));
    }
    auto built =
        node.construction->invoke(data.registry, node.native, arguments, options.result_resource);
    if (!built)
      return failure(built.error());
    candidate = std::move(*built);
  } else {
    candidate = meta::make_any(std::allocator_arg, options.result_resource, node.native);
  }
  if (!candidate)
    return failure(errc::invalid_type);
  auto restored =
      restore(data, index, candidate.borrow(), input, options, node.construction.has_value());
  if (!restored)
    return unexpected{std::move(restored).error()};
  return candidate;
}

status validate_input(const plan_set_data& data, std::size_t index, reader_node input,
                      const execution_options& options, bool construct) {
  if (options.max_depth > 256)
    return failure(errc::invalid_argument);
  auto remaining = options.max_nodes;
  return preflight(data, index, input, options, 1, remaining, construct);
}

result<meta::any, plan_error> construct_checked(const plan_set_data& data, std::size_t index,
                                                reader_node input,
                                                const execution_options& options) {
  auto checked = validate_input(data, index, input, options, true);
  if (!checked)
    return unexpected{std::move(checked).error()};
  auto descendants = options.max_nodes - 1;
  return construct_node(data, index, input, {options, descendants});
}

} // namespace

result<void, plan_error> detail::qualify_operations(const plan_set_data& plans, std::size_t index,
                                                    plan_operation requested) {
  caors::vector<unsigned> seen(plans.nodes.size());
  for (auto op : {plan_operation::capture, plan_operation::construct, plan_operation::restore_into,
                  plan_operation::replace}) {
    if ((static_cast<unsigned>(requested) & static_cast<unsigned>(op)) == 0)
      continue;
    auto checked = qualify(plans, index, seen, 1,
                           op == plan_operation::replace ? plan_operation::construct : op);
    if (!checked)
      return checked;
  }
  return {};
}

result<caors::vector<reference_occurrence>, plan_error>
plan::scan_references(reader_node input, execution_options options) const {
  const detail::diagnostic_context context{root_type(), plan_phase::scan_references};
  if (options.max_depth > 256)
    return context.fail(errc::invalid_argument);
  reference_scan scan{options};
  auto remaining = options.max_nodes;
  auto checked = preflight(*data_, index_, input, options, 1, remaining, false, &scan);
  if (!checked)
    return context.fail(std::move(checked).error());
  return std::move(scan.hits);
}

result<meta::any, plan_error> plan::construct(reader_node input, execution_options options) const {
  const detail::diagnostic_context context{root_type(), plan_phase::construct};
  if (!permits(plan_operation::construct))
    return context.fail(errc::unsupported);
  return context.finish(construct_checked(*data_, index_, input, options));
}

result<void, plan_error> plan::replace(const meta::value_ref& target, reader_node input,
                                       execution_options options) const {
  const detail::diagnostic_context context{root_type(), plan_phase::replace};
  if (!permits(plan_operation::replace))
    return context.fail(errc::unsupported);
  if (!data_->nodes[index_].native.same_context_type(target.get_type()))
    return context.fail(errc::invalid_type);
  if (!target.writable())
    return context.fail(errc::invalid_field);
  auto candidate = construct_checked(*data_, index_, input, options);
  if (!candidate)
    return context.fail(std::move(candidate).error());
  auto installed = target.set(std::move(*candidate));
  if (!installed)
    return context.fail(installed.error());
  return {};
}

result<void, plan_error> plan::restore_into(const meta::any_ref& target, reader_node input,
                                            execution_options options) const {
  const detail::diagnostic_context context{root_type(), plan_phase::restore_into};
  if (!permits(plan_operation::restore_into))
    return context.fail(errc::unsupported);
  if (!target.data() || !data_->registry.owns(target.get_type()) ||
      target.get_type().id() != data_->nodes[index_].native.id())
    return context.fail(errc::invalid_type);
  auto checked = validate_input(*data_, index_, input, options, false);
  if (!checked)
    return context.finish(std::move(checked));
  auto descendants = options.max_nodes - 1;
  return context.finish(restore(*data_, index_, target, input, {options, descendants}));
}

} // namespace caors::serialization

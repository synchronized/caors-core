// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/data_schema.h"
#include "caors/containers/set.h"

#include "../../base/utf8.h"
#include "../detail/map_key.h"
#include "../detail/validate_codec_schema.h"
#include "caors/serialization/error.h"

#include <algorithm>

namespace caors::serialization {
namespace {
using kind = caors::value_kind;

error invalid_schema_node(schema_node& node, std::span<const schema_node> nodes,
                          caors::set<caors::guid>& identities) {
  const auto valid = [&](std::size_t index) { return index < nodes.size(); };
  if (auto* scalar = std::get_if<kind>(&node))
    return *scalar >= kind::null && *scalar <= kind::binary ? error{} : errc::invalid_type;
  if (auto* ref = std::get_if<schema_reference>(&node))
    return ref->domain && ref->target ? error{} : errc::invalid_type;
  if (auto* record = std::get_if<schema_record>(&node)) {
    if ((!record->type && record->version) ||
        (record->type && !identities.insert(record->type).second))
      return errc::invalid_type;
    std::ranges::sort(record->fields, {}, &schema_field::name);
    std::string_view previous;
    for (const auto& field : record->fields) {
      if (field.name.empty() || !caors::detail::is_valid_utf8(field.name) || !valid(field.child))
        return errc::invalid_field;
      if (field.name == previous)
        return errc::duplicate_field;
      previous = field.name;
    }
  } else if (auto* seq = std::get_if<schema_sequence>(&node)) {
    if (!valid(seq->element) || (seq->mode != caors::sequence_mode::positional &&
                                 seq->mode != caors::sequence_mode::identified))
      return errc::invalid_type;
  } else if (auto* set = std::get_if<schema_set>(&node)) {
    if (!valid(set->element))
      return errc::missing_type;
    if (!detail::is_map_key_schema(nodes[set->element]))
      return errc::invalid_type;
  } else if (auto* map = std::get_if<schema_map>(&node)) {
    if (!valid(map->key) || !valid(map->mapped))
      return errc::missing_type;
    if (!detail::is_map_key_schema(nodes[map->key]))
      return errc::invalid_type;
  } else if (auto* opt = std::get_if<schema_optional>(&node)) {
    if (!valid(opt->element))
      return errc::missing_type;
    const auto& inner = nodes[opt->element];
    auto* opaque = std::get_if<schema_opaque>(&inner);
    auto* k = std::get_if<kind>(&inner);
    if (std::holds_alternative<schema_optional>(inner) || (opaque && opaque->nullable) ||
        (k && *k == kind::null))
      return errc::invalid_type;
  } else if (auto* enumeration = std::get_if<schema_enum>(&node)) {
    std::ranges::sort(enumeration->names);
    if (enumeration->names.empty() ||
        std::ranges::adjacent_find(enumeration->names) != enumeration->names.end())
      return errc::invalid_argument;
    for (const auto& name : enumeration->names)
      if (name.empty() || !caors::detail::is_valid_utf8(name))
        return errc::invalid_argument;
    for (const auto& [alias, name] : enumeration->aliases)
      if (alias.empty() || !caors::detail::is_valid_utf8(alias) ||
          std::ranges::binary_search(enumeration->names, alias) ||
          !std::ranges::binary_search(enumeration->names, name))
        return errc::invalid_argument;
  } else if (auto* tagged = std::get_if<schema_tagged>(&node)) {
    if (tagged->cases.empty())
      return errc::invalid_argument;
    caors::set<caors::guid> global_ids;
    caors::set<std::uint32_t> local_ids;
    caors::guid domain{};
    for (const auto& branch : tagged->cases) {
      if (!valid(branch.child))
        return errc::missing_type;
      if (auto* g = std::get_if<caors::global_tag>(&branch.tag)) {
        if (!g->id || domain || !global_ids.insert(g->id).second)
          return errc::invalid_argument;
      } else {
        const auto& tag = std::get<caors::scoped_tag>(branch.tag);
        if (!global_ids.empty() || !tag.domain || (domain && tag.domain != domain) ||
            !local_ids.insert(tag.id).second)
          return errc::invalid_argument;
        domain = tag.domain;
      }
    }
  }
  return {};
}

template <typename Error> class validator {
public:
  validator(std::span<const schema_node> schema, value_format_limits limits,
            caors::vector<schema_reference_occurrence>* hits = nullptr)
      : nodes_(schema), limits_(limits), hits_(hits) {}
  result<validation_status, Error> run(std::size_t root, const caors::value& v) {
    if (limits_.max_depth > 256) {
      fail(errc::invalid_argument, root);
      return unexpected{std::move(issue_)};
    }
    if (!visit(root, v, 1)) {
      // 仅在失败时沿调用栈收集位置，返回前转为从根到叶的顺序。
      std::ranges::reverse(issue_.path);
      return unexpected{std::move(issue_)};
    }
    return status_;
  }

private:
  bool fail(error cause, std::size_t index) {
    issue_.cause = cause;
    if constexpr (std::same_as<Error, schema_error>)
      issue_.node = index < nodes_.size() ? index : opaque_owner_;
    return false;
  }
  bool at_field(const caors::string& name) {
    if constexpr (std::same_as<Error, schema_error>)
      issue_.path.emplace_back(caors::property_step{name});
    else
      issue_.path.push_back(name);
    return false;
  }
  // 回溯时只给本子树内的命中补路径，纯校验和无引用分支不构造地址。
  template <class Step>
  bool descend(std::size_t index, const caors::value& v, std::size_t depth, Step step,
               bool key = false) {
    const auto start = hits_ ? hits_->size() : 0;
    if (!visit(index, v, depth))
      return false;
    if (hits_) {
      for (auto i = start; i < hits_->size(); ++i) {
        auto& location = (*hits_)[i].location;
        location.path.emplace_back(step());
        if (key)
          location.map_key = true;
      }
    }
    return true;
  }
  bool visit(std::size_t index, const caors::value& v, std::size_t depth) {
    if (depth > limits_.max_depth)
      return fail(errc::recursion_limit, index);
    const auto large = std::make_error_code(std::errc::value_too_large);
    if (!limits_.max_nodes)
      return fail(large, index);
    --limits_.max_nodes;
    // nodes_.size() 在本次遍历内代表 opaque 子节点，只检查通用结构与预算。
    const auto* shape = index < nodes_.size() ? &nodes_[index] : nullptr;
    if (shape) {
      if (auto* opt = std::get_if<schema_optional>(shape)) {
        if (v.kind() == kind::null)
          return true;
        index = opt->element;
        shape = &nodes_[index];
      }
      if (auto* opaque = std::get_if<schema_opaque>(shape)) {
        if (!opaque->nullable && v.kind() == kind::null)
          return fail(errc::invalid_type, index);
        if (hits_)
          return fail(errc::unsupported, index);
        opaque_owner_ = index;
        status_ = validation_status::contains_opaque;
        shape = nullptr;
      }
    }
    const auto any = nodes_.size();
    if (shape) {
      if (auto* ref = std::get_if<schema_reference>(shape)) {
        const auto* id = v.get_if<caors::guid>();
        if (!id)
          return fail(errc::invalid_type, index);
        if (hits_ && *id)
          hits_->push_back({*id, *ref, {}});
        return true;
      }
      if (auto* scalar = std::get_if<kind>(shape)) {
        if (v.kind() != *scalar)
          return fail(errc::invalid_type, index);
      } else if (auto* e = std::get_if<schema_enum>(shape)) {
        const auto* text = v.as_string();
        if (!text || (!std::ranges::binary_search(e->names, *text) && !e->aliases.contains(*text)))
          return fail(errc::invalid_type, index);
      } else if ((std::holds_alternative<schema_record>(*shape) && !v.as_record()) ||
                 (std::holds_alternative<schema_sequence>(*shape) && !v.as_sequence()) ||
                 (std::holds_alternative<schema_set>(*shape) && !v.as_set()) ||
                 (std::holds_alternative<schema_map>(*shape) && !v.as_map()) ||
                 (std::holds_alternative<schema_tagged>(*shape) && !v.as_tagged()))
        return fail(errc::invalid_type, index);
    }
    if (auto* text = v.as_string()) {
      if (text->size() > limits_.max_string_bytes)
        return fail(large, index);
      if (!caors::detail::is_valid_utf8(*text))
        return fail(errc::invalid_argument, index);
    } else if (auto* b = v.get_if<caors::shared_byte_buffer>()) {
      if (b->view().size() > limits_.max_binary_bytes)
        return fail(large, index);
    } else if (auto* r = v.as_record()) {
      const auto* contract = shape ? std::get_if<schema_record>(shape) : nullptr;
      if (contract && contract->type != r->type)
        return fail(errc::invalid_type, index);
      if (r->fields.size() > limits_.max_container_items)
        return fail(large, index);
      std::size_t pos = 0;
      const auto missing = [&](const schema_field& f) {
        fail(errc::not_found, index);
        return at_field(f.name);
      };
      for (const auto& f : r->fields) {
        if (f.name.size() > limits_.max_string_bytes)
          return fail(large, index);
        if (!caors::detail::is_valid_utf8(f.name))
          return fail(errc::invalid_field, index);
        auto next = any;
        if (contract) {
          while (pos < contract->fields.size() && contract->fields[pos].name < f.name) {
            if (contract->fields[pos].required)
              return missing(contract->fields[pos]);
            ++pos;
          }
          if (pos == contract->fields.size() || contract->fields[pos].name != f.name) {
            fail(errc::invalid_field, index);
            return at_field(f.name);
          }
          next = contract->fields[pos++].child;
        }
        if (!descend(next, f.content, depth + 1, [&] { return caors::property_step{f.name}; }))
          return at_field(f.name);
      }
      while (contract && pos < contract->fields.size()) {
        if (contract->fields[pos].required)
          return missing(contract->fields[pos]);
        ++pos;
      }
    } else if (auto* seq = v.as_sequence()) {
      const auto* contract = shape ? std::get_if<schema_sequence>(shape) : nullptr;
      if (contract &&
          (seq->mode() != contract->mode || (contract->extent && *contract->extent != seq->size())))
        return fail(errc::invalid_type, index);
      if (seq->size() > limits_.max_container_items)
        return fail(large, index);
      for (std::size_t i = 0; i < seq->size(); ++i) {
        const auto& element = (*seq)[i];
        if (!descend(contract ? contract->element : any, element, depth + 1,
                     [&]() -> caors::value_step {
                       if (seq->mode() == caors::sequence_mode::identified)
                         return caors::identity_step{*seq->identity_at(i)};
                       return caors::index_step{i};
                     })) {
          if constexpr (std::same_as<Error, schema_error>) {
            if (seq->mode() == caors::sequence_mode::identified)
              issue_.path.emplace_back(caors::identity_step{*seq->identity_at(i)});
            else
              issue_.path.emplace_back(caors::index_step{i});
          } else {
            issue_.path.emplace_back(std::to_string(i));
          }
          return false;
        }
      }
    } else if (auto* set = v.as_set()) {
      const auto* contract = shape ? std::get_if<schema_set>(shape) : nullptr;
      if (set->elements.size() > limits_.max_container_items)
        return fail(large, index);
      for (std::size_t i = 0; i < set->elements.size(); ++i) {
        const auto& e = set->elements[i];
        if (!descend(contract ? contract->element : any, e, depth + 1,
                     [&] { return caors::key_step{e}; })) {
          if constexpr (std::same_as<Error, schema_error>)
            issue_.path.emplace_back(caors::key_step{e});
          else
            issue_.path.emplace_back(std::to_string(i));
          return false;
        }
      }
    } else if (auto* map = v.as_map()) {
      const auto* contract = shape ? std::get_if<schema_map>(shape) : nullptr;
      if (map->entries.size() > limits_.max_container_items)
        return fail(large, index);
      for (std::size_t i = 0; i < map->entries.size(); ++i) {
        const auto& e = map->entries[i];
        const auto step = [&] { return caors::key_step{e.key}; };
        const bool valid_key =
            descend(contract ? contract->key : any, e.key, depth + 1, step, true);
        if (!valid_key || !descend(contract ? contract->mapped : any, e.content, depth + 1, step)) {
          if constexpr (std::same_as<Error, schema_error>) {
            issue_.path.emplace_back(caors::key_step{e.key});
          } else {
            issue_.path.emplace_back(valid_key ? "value" : "key");
            issue_.path.emplace_back(std::to_string(i));
          }
          return false;
        }
      }
    } else if (auto* tag = v.as_tagged()) {
      auto next = any;
      if (shape) {
        const auto& cases = std::get<schema_tagged>(*shape).cases;
        auto branch = std::ranges::find(cases, tag->tag, &schema_case::tag);
        if (branch == cases.end())
          return fail(errc::invalid_type, index);
        next = branch->child;
      }
      if (!descend(next, tag->content, depth + 1, [&] { return caors::tagged_step{tag->tag}; })) {
        if constexpr (std::same_as<Error, schema_error>)
          issue_.path.emplace_back(caors::tagged_step{tag->tag});
        else if (const auto* scoped = std::get_if<caors::scoped_tag>(&tag->tag))
          issue_.path.emplace_back(std::to_string(scoped->id));
        else
          issue_.path.emplace_back("$value");
        return false;
      }
    }
    return true;
  }
  std::span<const schema_node> nodes_;
  value_format_limits limits_;
  validation_status status_ = validation_status::complete;
  std::size_t opaque_owner_{};
  caors::vector<schema_reference_occurrence>* hits_;
  Error issue_{};
};
} // namespace

result<data_schema, schema_error> data_schema::sub_schema(std::size_t index) const {
  if (index >= nodes_->size())
    return unexpected{schema_error{errc::missing_type, index}};
  return data_schema{nodes_, index};
}
result<data_schema, schema_error> data_schema::build(std::span<const schema_node> input,
                                                     std::size_t root) {
  if (root >= input.size())
    return unexpected{schema_error{errc::missing_type, root}};
  auto nodes = std::make_shared<caors::vector<schema_node>>(input.begin(), input.end());
  caors::set<caors::guid> identities;
  for (std::size_t i = 0; i < nodes->size(); ++i)
    if (auto e = invalid_schema_node((*nodes)[i], *nodes, identities); e.failed())
      return unexpected{schema_error{e, i}};
  return data_schema{std::move(nodes), root};
}

result<validation_status, schema_error> data_schema::validate(const caors::value& v,
                                                              value_format_limits limits) const {
  return validator<schema_error>{nodes(), limits}.run(root_, v);
}

result<caors::vector<schema_reference_occurrence>, schema_error>
data_schema::scan_references(const caors::value& v, value_format_limits limits) const {
  caors::vector<schema_reference_occurrence> hits;
  auto checked = validator<schema_error>{nodes(), limits, &hits}.run(root_, v);
  if (!checked)
    return unexpected{std::move(checked).error()};
  for (auto& hit : hits)
    std::ranges::reverse(hit.location.path);
  return hits;
}

result<void, plan_error> detail::validate_codec_schema(const data_schema& schema,
                                                       const caors::value& value,
                                                       value_format_limits limits) {
  auto checked = validator<plan_error>{schema.nodes(), limits}.run(schema.root(), value);
  if (!checked)
    return unexpected{std::move(checked).error()};
  return {};
}
} // namespace caors::serialization

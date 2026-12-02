// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/data_schema.h"

#include "caors/serialization/error.h"
#include "detail/utf8.h"

#include <algorithm>

namespace caors::serialization {
namespace {
using kind = core::value_kind;

error invalid_schema_node(schema_node& node, std::span<const schema_node> nodes,
                          base::set<base::guid>& identities) {
  const auto valid = [&](std::size_t index) { return index < nodes.size(); };
  if (auto* scalar = std::get_if<kind>(&node))
    return *scalar >= kind::null && *scalar <= kind::binary ? error{} : errc::invalid_type;
  if (auto* record = std::get_if<schema_record>(&node)) {
    if ((!record->type && record->version) ||
        (record->type && !identities.insert(record->type).second))
      return errc::invalid_type;
    std::ranges::sort(record->fields, {}, &schema_field::name);
    std::string_view previous;
    for (const auto& field : record->fields) {
      if (field.name.empty() || !detail::is_valid_utf8(field.name) || !valid(field.child))
        return errc::invalid_field;
      if (field.name == previous)
        return errc::duplicate_field;
      previous = field.name;
    }
  } else if (auto* seq = std::get_if<schema_sequence>(&node)) {
    if (!valid(seq->element) || (seq->mode != core::sequence_mode::positional &&
                                 seq->mode != core::sequence_mode::identified))
      return errc::invalid_type;
  } else if (auto* map = std::get_if<schema_map>(&node)) {
    if (!valid(map->key) || !valid(map->mapped))
      return errc::missing_type;
    if (!std::holds_alternative<schema_enum>(nodes[map->key])) {
      const auto* k = std::get_if<kind>(&nodes[map->key]);
      if (!k || (*k != kind::boolean && *k != kind::int64 && *k != kind::uint64 &&
                 *k != kind::string && *k != kind::guid))
        return errc::invalid_type;
    }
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
      if (name.empty() || !detail::is_valid_utf8(name))
        return errc::invalid_argument;
    for (const auto& [alias, name] : enumeration->aliases)
      if (alias.empty() || !detail::is_valid_utf8(alias) ||
          std::ranges::binary_search(enumeration->names, alias) ||
          !std::ranges::binary_search(enumeration->names, name))
        return errc::invalid_argument;
  } else if (auto* tagged = std::get_if<schema_tagged>(&node)) {
    if (tagged->cases.empty())
      return errc::invalid_argument;
    base::set<base::guid> global_ids;
    base::set<std::uint32_t> local_ids;
    base::guid domain{};
    for (const auto& branch : tagged->cases) {
      if (!valid(branch.child))
        return errc::missing_type;
      if (auto* g = std::get_if<core::global_tag>(&branch.tag)) {
        if (!g->id || domain || !global_ids.insert(g->id).second)
          return errc::invalid_argument;
      } else {
        const auto& tag = std::get<core::scoped_tag>(branch.tag);
        if (!global_ids.empty() || !tag.domain || (domain && tag.domain != domain) ||
            !local_ids.insert(tag.id).second)
          return errc::invalid_argument;
        domain = tag.domain;
      }
    }
  }
  return {};
}

class validator {
public:
  validator(std::span<const schema_node> schema, value_format_limits limits)
      : nodes_(schema), limits_(limits) {}
  result<validation_status, schema_error> run(std::size_t root, const core::value& v) {
    if (!visit(root, v, 1))
      return unexpected{std::move(issue_)};
    return status_;
  }

private:
  bool fail(error cause, std::size_t index) {
    issue_ = {cause, index < nodes_.size() ? index : opaque_owner_, path_};
    return false;
  }
  bool child(std::size_t index, const core::value& v, std::size_t depth, core::value_step step) {
    path_.push_back(std::move(step));
    const bool ok = visit(index, v, depth + 1);
    path_.pop_back();
    return ok;
  }
  bool visit(std::size_t index, const core::value& v, std::size_t depth) {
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
        opaque_owner_ = index;
        status_ = validation_status::contains_opaque;
        shape = nullptr;
      }
    }
    const auto any = nodes_.size();
    if (shape) {
      if (auto* scalar = std::get_if<kind>(shape)) {
        if (v.kind() != *scalar)
          return fail(errc::invalid_type, index);
      } else if (auto* e = std::get_if<schema_enum>(shape)) {
        const auto* text = v.as_string();
        if (!text || (!std::ranges::binary_search(e->names, *text) && !e->aliases.contains(*text)))
          return fail(errc::invalid_type, index);
      } else if ((std::holds_alternative<schema_record>(*shape) && !v.as_record()) ||
                 (std::holds_alternative<schema_sequence>(*shape) && !v.as_sequence()) ||
                 (std::holds_alternative<schema_map>(*shape) && !v.as_map()) ||
                 (std::holds_alternative<schema_tagged>(*shape) && !v.as_tagged()))
        return fail(errc::invalid_type, index);
    }
    if (auto* text = v.as_string()) {
      if (text->size() > limits_.max_string_bytes)
        return fail(large, index);
      if (!detail::is_valid_utf8(*text))
        return fail(errc::invalid_argument, index);
    } else if (auto* b = v.get_if<core::shared_byte_buffer>()) {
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
        path_.push_back(core::property_step{f.name});
        return fail(errc::not_found, index);
      };
      for (const auto& f : r->fields) {
        if (f.name.size() > limits_.max_string_bytes)
          return fail(large, index);
        if (!detail::is_valid_utf8(f.name))
          return fail(errc::invalid_field, index);
        auto next = any;
        if (contract) {
          while (pos < contract->fields.size() && contract->fields[pos].name < f.name) {
            if (contract->fields[pos].required)
              return missing(contract->fields[pos]);
            ++pos;
          }
          if (pos == contract->fields.size() || contract->fields[pos].name != f.name) {
            path_.push_back(core::property_step{f.name});
            return fail(errc::invalid_field, index);
          }
          next = contract->fields[pos++].child;
        }
        if (!child(next, f.content, depth, core::property_step{f.name}))
          return false;
      }
      while (contract && pos < contract->fields.size()) {
        if (contract->fields[pos].required)
          return missing(contract->fields[pos]);
        ++pos;
      }
    } else if (auto* seq = v.as_sequence()) {
      const auto* contract = shape ? std::get_if<schema_sequence>(shape) : nullptr;
      if (contract && (seq->mode != contract->mode ||
                       (contract->extent && *contract->extent != seq->elements.size())))
        return fail(errc::invalid_type, index);
      if (seq->elements.size() > limits_.max_container_items)
        return fail(large, index);
      for (std::size_t i = 0; i < seq->elements.size(); ++i) {
        const auto& e = seq->elements[i];
        core::value_step step = core::index_step{i};
        if (seq->mode == core::sequence_mode::identified)
          step = core::identity_step{e.identity};
        if (!child(contract ? contract->element : any, e.content, depth, std::move(step)))
          return false;
      }
    } else if (auto* map = v.as_map()) {
      const auto* contract = shape ? std::get_if<schema_map>(shape) : nullptr;
      if (map->entries.size() > limits_.max_container_items)
        return fail(large, index);
      for (const auto& e : map->entries) {
        if (!child(contract ? contract->key : any, e.key, depth, core::key_step{e.key}) ||
            !child(contract ? contract->mapped : any, e.content, depth, core::key_step{e.key}))
          return false;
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
      return child(next, tag->content, depth, core::tagged_step{tag->tag});
    }
    return true;
  }
  std::span<const schema_node> nodes_;
  value_format_limits limits_;
  validation_status status_ = validation_status::complete;
  core::value_path path_;
  std::size_t opaque_owner_{};
  schema_error issue_{};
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
  auto nodes = std::make_shared<base::vector<schema_node>>(input.begin(), input.end());
  base::set<base::guid> identities;
  for (std::size_t i = 0; i < nodes->size(); ++i)
    if (auto e = invalid_schema_node((*nodes)[i], *nodes, identities))
      return unexpected{schema_error{e, i}};
  return data_schema{std::move(nodes), root};
}

result<data_schema, schema_error>
data_schema::from_records(base::guid root, std::span<const record_schema> records) {
  base::vector<schema_node> nodes(records.size());
  base::map<base::guid, std::size_t> ids;
  for (std::size_t i = 0; i < records.size(); ++i)
    if (!records[i].type || !records[i].version || !ids.emplace(records[i].type, i).second)
      return unexpected{schema_error{errc::invalid_argument, i}};
  if (!ids.contains(root))
    return unexpected{schema_error{errc::missing_type}};
  const auto leaf = [&](kind type, base::guid id) -> std::optional<std::size_t> {
    if (type == kind::record) {
      auto it = ids.find(id);
      if (it == ids.end())
        return {};
      return it->second;
    }
    if (id || type < kind::null || type > kind::binary)
      return {};
    nodes.emplace_back(type);
    return nodes.size() - 1;
  };
  for (std::size_t i = 0; i < records.size(); ++i) {
    const auto& r = records[i];
    schema_record def{r.type, r.version};
    for (const auto& f : r.fields) {
      std::optional<std::size_t> next;
      if (f.kind == kind::sequence && f.element && !f.record_type) {
        next = leaf(f.element->kind, f.element->record_type);
        if (next) {
          nodes.emplace_back(schema_sequence{*next});
          next = nodes.size() - 1;
        }
      } else if (!f.element)
        next = leaf(f.kind, f.record_type);
      if (!next) {
        auto id = f.element ? f.element->record_type : f.record_type;
        const auto cause = id && !ids.contains(id) ? errc::missing_type : errc::invalid_type;
        return unexpected{schema_error{cause, i, {core::property_step{f.name}}}};
      }
      def.fields.push_back({f.name, *next, f.required});
    }
    nodes[i] = std::move(def);
  }
  return build(nodes, ids.at(root));
}

result<validation_status, schema_error> data_schema::validate(const core::value& v,
                                                              value_format_limits limits) const {
  if (limits.max_depth > 256)
    return unexpected{schema_error{errc::invalid_argument, root_}};
  return validator{nodes(), limits}.run(root_, v);
}
} // namespace caors::serialization

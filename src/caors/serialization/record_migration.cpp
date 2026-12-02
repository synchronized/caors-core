// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/record_migration.h"

#include "detail/utf8.h"

#include <optional>

namespace caors::serialization {
namespace detail {
struct record_migration_data {
  struct field_shape {
    core::value_kind kind;
    bool required;
    base::guid record_type;
    std::optional<sequence_element_schema> element;
    bool operator==(const field_shape&) const = default;
  };

  struct record_shape {
    std::uint32_t version;
    base::map<base::string, field_shape, std::less<>> fields;
  };

  using record_graph = base::map<base::guid, record_shape>;
  base::guid root;
  base::guid revised;
  record_graph source;
  // 空目标名专指删除。合法字段名都非空。
  base::map<base::string, base::string, std::less<>> edits;

  std::string_view mapped_name(base::guid owner, std::string_view name) const {
    if (owner == revised) {
      auto found = edits.find(name);
      if (found != edits.end())
        return found->second;
    }
    return name;
  }
};
} // namespace detail

namespace {
using detail::record_migration_data;
using record_graph = record_migration_data::record_graph;

unexpected<migration_error> issue(error cause, base::guid type) {
  return unexpected{migration_error{cause, type}};
}
unexpected<migration_error> field_issue(error cause, base::guid type, std::string_view name) {
  return unexpected{migration_error{cause, type, {core::property_step{base::string{name}}}}};
}

bool supported_leaf(core::value_kind kind) {
  using enum core::value_kind;
  switch (kind) {
  case null:
  case boolean:
  case int64:
  case uint64:
  case float32:
  case float64:
  case guid:
  case string:
  case binary:
  case record:
    return true;
  default:
    return false;
  }
}

result<record_graph, migration_error> read_graph(std::span<const record_schema> schemas) {
  record_graph graph;
  for (const auto& schema : schemas) {
    if (!schema.type || !schema.version)
      return issue(errc::invalid_argument, schema.type);
    auto [record, added] =
        graph.try_emplace(schema.type, record_migration_data::record_shape{schema.version, {}});
    if (!added)
      return issue(errc::already_exists, schema.type);
    for (const auto& field : schema.fields) {
      if (field.name.empty() || !detail::is_valid_utf8(field.name))
        return field_issue(errc::invalid_field, schema.type, field.name);
      if (field.kind != core::value_kind::sequence && !supported_leaf(field.kind))
        return field_issue(errc::unsupported, schema.type, field.name);
      if ((field.kind == core::value_kind::record) != static_cast<bool>(field.record_type))
        return field_issue(errc::invalid_type, schema.type, field.name);
      if ((field.kind == core::value_kind::sequence) != field.element.has_value())
        return field_issue(errc::invalid_type, schema.type, field.name);
      if (field.element) {
        if (!supported_leaf(field.element->kind))
          return field_issue(errc::unsupported, schema.type, field.name);
        if ((field.element->kind == core::value_kind::record) !=
            static_cast<bool>(field.element->record_type))
          return field_issue(errc::invalid_type, schema.type, field.name);
      }
      if (!record->second.fields
               .emplace(field.name,
                        record_migration_data::field_shape{field.kind, field.required,
                                                           field.record_type, field.element})
               .second)
        return field_issue(errc::duplicate_field, schema.type, field.name);
    }
  }
  for (const auto& [owner, record] : graph)
    for (const auto& [name, field] : record.fields)
      if ((field.record_type && !graph.contains(field.record_type)) ||
          (field.element && field.element->record_type &&
           !graph.contains(field.element->record_type)))
        return field_issue(errc::missing_type, owner, name);
  return graph;
}

result<void, migration_error> bind_revision(record_migration_data& data, const record_graph& target,
                                            const record_revision& revision) {
  auto old = data.source.find(revision.type);
  auto next = target.find(revision.type);
  if (old == data.source.end() || next == target.end())
    return issue(errc::missing_type, revision.type);
  if (old->second.version != revision.from_version || next->second.version != revision.to_version ||
      revision.to_version <= revision.from_version ||
      revision.to_version - revision.from_version != 1)
    return issue(errc::invalid_argument, revision.type);

  for (const auto& rename : revision.renames) {
    if (!old->second.fields.contains(rename.from) || rename.from == rename.to ||
        !next->second.fields.contains(rename.to))
      return field_issue(errc::invalid_field, revision.type, rename.from);
    if (!data.edits.emplace(rename.from, rename.to).second)
      return field_issue(errc::duplicate_field, revision.type, rename.from);
  }
  for (const auto& name : revision.removals) {
    if (!old->second.fields.contains(name))
      return field_issue(errc::invalid_field, revision.type, name);
    if (!data.edits.try_emplace(name).second)
      return field_issue(errc::duplicate_field, revision.type, name);
  }
  base::set<std::string_view> retained;
  for (const auto& [name, shape] : old->second.fields) {
    const auto mapped = data.mapped_name(revision.type, name);
    if (mapped.empty())
      continue;
    auto field = next->second.fields.find(mapped);
    if (field == next->second.fields.end())
      return field_issue(errc::invalid_field, revision.type, name);
    if (field->second != shape)
      return field_issue(errc::invalid_type, revision.type, name);
    if (!retained.insert(mapped).second)
      return field_issue(errc::duplicate_field, revision.type, mapped);
  }
  for (const auto& [name, shape] : next->second.fields)
    if (!retained.contains(name) && (shape.required || old->second.fields.contains(name)))
      return field_issue(errc::invalid_field, revision.type, name);
  return {};
}

// 目标字段的类型、必需性、名称唯一性已在 build 时逐项证明。运行时只遍历一次源树，
// 同时检查被删除字段的旧契约；首个改动之前复用原记录及其子节点。
using change = std::optional<core::value>;
result<change, migration_error> migrate_record(const record_migration_data& data, base::guid owner,
                                               const core::value& input, std::size_t depth,
                                               migration_limits& budget);

result<change, migration_error> migrate_node(const record_migration_data& data, base::guid owner,
                                             core::value_kind kind, base::guid record_type,
                                             const sequence_element_schema* element,
                                             const core::value& input, std::size_t depth,
                                             migration_limits& budget) {
  if (depth > budget.max_depth)
    return issue(errc::recursion_limit, owner);
  if (!budget.max_nodes)
    return issue(std::make_error_code(std::errc::value_too_large), owner);
  --budget.max_nodes;
  if (input.kind() != kind)
    return issue(errc::invalid_type, owner);
  if (record_type)
    return migrate_record(data, record_type, input, depth, budget);
  if (!element)
    return change{};
  const auto& sequence = *input.as_sequence();
  if (sequence.mode != core::sequence_mode::positional)
    return issue(errc::invalid_type, owner);
  std::optional<base::vector<core::sequence_element>> output;
  for (auto it = sequence.elements.begin(); it != sequence.elements.end(); ++it) {
    auto child = migrate_node(data, owner, element->kind, element->record_type, nullptr,
                              it->content, depth + 1, budget);
    if (!child) {
      auto diagnostic = std::move(child).error();
      const auto index = static_cast<std::size_t>(it - sequence.elements.begin());
      diagnostic.path.insert(diagnostic.path.begin(), core::index_step{index});
      return unexpected{std::move(diagnostic)};
    }
    if (!output && *child)
      output.emplace(sequence.elements.begin(), it);
    if (output)
      output->push_back({{}, *child ? std::move(**child) : it->content});
  }
  if (!output)
    return change{};
  auto published = core::value::sequence(sequence.mode, *output);
  if (!published)
    return issue(published.error(), owner);
  return change{std::move(*published)};
}

result<change, migration_error> migrate_record(const record_migration_data& data, base::guid owner,
                                               const core::value& input, std::size_t depth,
                                               migration_limits& budget) {
  auto* record = input.as_record();
  if (!record || record->type != owner)
    return issue(errc::invalid_type, owner);
  const auto& fields = data.source.at(owner).fields;
  auto schema = fields.begin();
  std::optional<base::vector<core::record_field>> output;
  for (auto it = record->fields.begin(); it != record->fields.end(); ++it) {
    const auto& [name, content] = *it;
    while (schema != fields.end() && schema->first < name) {
      if (schema->second.required)
        return field_issue(errc::not_found, owner, schema->first);
      ++schema;
    }
    if (schema == fields.end() || schema->first != name)
      return field_issue(errc::invalid_field, owner, name);
    const auto& field = schema->second;
    ++schema;
    auto migrated =
        migrate_node(data, owner, field.kind, field.record_type,
                     field.element ? &*field.element : nullptr, content, depth + 1, budget);
    if (!migrated) {
      auto diagnostic = std::move(migrated).error();
      diagnostic.path.insert(diagnostic.path.begin(), core::property_step{name});
      return unexpected{std::move(diagnostic)};
    }
    auto& child = *migrated;
    const auto mapped = data.mapped_name(owner, name);
    if (!output && (mapped != name || child)) {
      output.emplace(record->fields.begin(), it);
    }
    if (output && !mapped.empty())
      output->push_back({base::string{mapped}, child ? std::move(*child) : content});
  }
  for (; schema != fields.end(); ++schema)
    if (schema->second.required)
      return field_issue(errc::not_found, owner, schema->first);
  if (!output)
    return change{};
  auto published = core::value::record(owner, *output);
  if (!published)
    return issue(published.error(), owner);
  return change{std::move(*published)};
}
} // namespace

result<record_migration, migration_error>
record_migration::build(base::guid root, std::span<const record_schema> source,
                        std::span<const record_schema> target, const record_revision& revision) {
  auto before = read_graph(source);
  if (!before)
    return unexpected{std::move(before).error()};
  auto after = read_graph(target);
  if (!after)
    return unexpected{std::move(after).error()};
  if (!before->contains(root) || !after->contains(root))
    return issue(errc::missing_type, root);
  for (const auto& [owner, shape] : *before) {
    if (owner == revision.type)
      continue;
    auto next = after->find(owner);
    if (next != after->end() &&
        (next->second.version != shape.version || next->second.fields != shape.fields))
      return issue(errc::invalid_type, owner);
  }
  auto data = std::make_shared<record_migration_data>(
      record_migration_data{root, revision.type, std::move(*before), {}});
  auto status = bind_revision(*data, *after, revision);
  if (!status)
    return unexpected{std::move(status).error()};
  return record_migration{std::move(data)};
}

result<core::value, migration_error> record_migration::migrate(const core::value& source,
                                                               migration_limits limits) const {
  if (!data_)
    return issue(errc::invalid_argument, {});
  if (limits.max_depth > 256)
    return issue(errc::invalid_argument, data_->root);
  auto changed = migrate_node(*data_, data_->root, core::value_kind::record, data_->root, nullptr,
                              source, 1, limits);
  if (!changed)
    return unexpected{std::move(changed).error()};
  return *changed ? std::move(**changed) : source;
}

path_migration_result record_migration::migrate_path(std::span<const core::value_step> path) const {
  using enum path_mapping_status;
  if (!data_)
    return {unresolved, {}};
  path_migration_result result{unchanged, {}};
  auto owner = data_->root;
  const sequence_element_schema* element = nullptr;
  for (const auto& step : path) {
    if (element) {
      const auto* index = std::get_if<core::index_step>(&step);
      if (!index)
        return {unresolved, {}};
      if (result.status != removed)
        result.path.push_back(*index);
      owner = element->record_type;
      element = nullptr;
      continue;
    }
    const auto* property = std::get_if<core::property_step>(&step);
    if (!owner || !property)
      return {unresolved, {}};
    const auto& fields = data_->source.at(owner).fields;
    auto field = fields.find(property->name);
    if (field == fields.end())
      return {unresolved, {}};
    const auto name = data_->mapped_name(owner, property->name);
    if (name.empty()) {
      result = {removed, {}};
    } else if (result.status != removed) {
      if (name != property->name)
        result.status = remapped;
      result.path.push_back(core::property_step{base::string{name}});
    }
    owner = field->second.record_type;
    element = field->second.element ? &*field->second.element : nullptr;
  }
  return result;
}
} // namespace caors::serialization

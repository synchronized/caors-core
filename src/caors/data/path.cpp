// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/path.h"

#include "map_key_order.h"
#include "path_edge.h"
#include <algorithm>
#include <array>
#include <limits>

namespace caors {
namespace {
// 用单字段记录区分每种步骤，避免持久化 variant 下标或按字符串猜测键类型。
value path_field(const char* name, value content) {
  return value::record({}, std::array{record_field{name, std::move(content)}}).value();
}

const record_field* only_field(const value& node) noexcept {
  const auto* record = node.as_record();
  return record && !record->type && record->fields.size() == 1 ? &record->fields.front() : nullptr;
}

result<value, path_errc> encode_step(const value_step& step) {
  if (const auto* field = std::get_if<property_step>(&step)) {
    auto name = value::text(field->name);
    if (name)
      return path_field("property", std::move(*name));
  } else if (const auto* index = std::get_if<index_step>(&step)) {
    return path_field("index", value{index->index});
  } else if (const auto* id = std::get_if<identity_step>(&step)) {
    if (id->identity)
      return path_field("identity", value{id->identity});
  } else if (const auto* key = std::get_if<key_step>(&step)) {
    if (key->key.is_map_key())
      return path_field("key", key->key);
  } else if (const auto* tag = std::get_if<tagged_step>(&step)) {
    auto branch = value::tagged(tag->tag, {});
    if (branch)
      return path_field("tagged", std::move(*branch));
  }
  return unexpected{path_errc::invalid_key};
}

result<value_step, path_errc> decode_step(const value& node) {
  const auto* field = only_field(node);
  if (!field)
    return unexpected{path_errc::wrong_kind};
  const auto& content = field->content;
  if (field->name == "property") {
    if (const auto* name = content.as_string())
      return value_step{property_step{*name}};
  } else if (field->name == "index") {
    if (const auto* index = content.get_if<std::uint64_t>()) {
      if (*index > (std::numeric_limits<std::size_t>::max)())
        return unexpected{path_errc::invalid_key};
      return value_step{index_step{static_cast<std::size_t>(*index)}};
    }
  } else if (field->name == "identity") {
    if (const auto* id = content.get_if<guid>()) {
      if (!*id)
        return unexpected{path_errc::invalid_key};
      return value_step{identity_step{*id}};
    }
  } else if (field->name == "key") {
    if (!content.is_map_key())
      return unexpected{path_errc::invalid_key};
    return value_step{key_step{content}};
  } else if (field->name == "tagged") {
    if (const auto* tag = content.as_tagged(); tag && tag->content.kind() == value_kind::null)
      return value_step{tagged_step{tag->tag}};
  }
  return unexpected{path_errc::wrong_kind};
}

} // namespace

result<detail::path_edge, path_errc> detail::locate_edge(const value& parent, const value_step& step) {
  if (auto* field = std::get_if<property_step>(&step)) {
    auto* record = parent.as_record();
    if (!record)
      return unexpected{path_errc::wrong_kind};
    const auto& fields = record->fields;
    auto it = std::ranges::lower_bound(fields, field->name, {}, &record_field::name);
    if (it == fields.end() || it->name != field->name)
      return unexpected{path_errc::missing};
    return path_edge{&it->content, static_cast<std::size_t>(it - fields.begin())};
  }
  if (auto* index = std::get_if<index_step>(&step)) {
    auto* seq = parent.as_sequence();
    if (!seq || seq->mode != sequence_mode::positional)
      return unexpected{path_errc::wrong_kind};
    if (index->index >= seq->elements.size())
      return unexpected{path_errc::missing};
    return path_edge{&seq->elements[index->index].content, index->index};
  }
  if (auto* id = std::get_if<identity_step>(&step)) {
    auto* seq = parent.as_sequence();
    if (!seq || seq->mode != sequence_mode::identified)
      return unexpected{path_errc::wrong_kind};
    if (!id->identity)
      return unexpected{path_errc::invalid_key};
    auto it = std::ranges::find(seq->elements, id->identity, &sequence_element::identity);
    if (it == seq->elements.end())
      return unexpected{path_errc::missing};
    return path_edge{&it->content, static_cast<std::size_t>(it - seq->elements.begin())};
  }
  if (auto* key = std::get_if<key_step>(&step)) {
    if (auto* set = parent.as_set()) {
      if (!key->key.is_map_key())
        return unexpected{path_errc::invalid_key};
      auto it = std::ranges::lower_bound(set->elements, key->key, detail::map_key_less);
      if (it == set->elements.end() || *it != key->key)
        return unexpected{path_errc::missing};
      return path_edge{&*it, static_cast<std::size_t>(it - set->elements.begin())};
    }
    auto* table = parent.as_map();
    if (!table)
      return unexpected{path_errc::wrong_kind};
    if (!key->key.is_map_key())
      return unexpected{path_errc::invalid_key};
    auto it =
        std::ranges::lower_bound(table->entries, key->key, detail::map_key_less, &map_entry::key);
    if (it == table->entries.end() || it->key != key->key)
      return unexpected{path_errc::missing};
    return path_edge{&it->content, static_cast<std::size_t>(it - table->entries.begin())};
  }
  auto* tagged = parent.as_tagged();
  if (!tagged)
    return unexpected{path_errc::wrong_kind};
  if (tagged->tag != std::get<tagged_step>(step).tag)
    return unexpected{path_errc::tag_mismatch};
  return path_edge{&tagged->content, 0};
}

namespace {

// 原树已验证，替换内容不改变名称、键、身份或标记。
value rebuild(const value& parent, std::size_t index, value child) {
  if (auto* record = parent.as_record()) {
    auto fields = record->fields;
    fields[index].content = std::move(child);
    return *value::record(record->type, fields);
  }
  if (auto* seq = parent.as_sequence()) {
    auto elements = seq->elements;
    elements[index].content = std::move(child);
    return *value::sequence(seq->mode, elements);
  }
  if (auto* map = parent.as_map()) {
    auto entries = map->entries;
    entries[index].content = std::move(child);
    return *value::map(entries);
  }
  return *value::tagged(parent.as_tagged()->tag, std::move(child));
}
} // namespace

result<value, value_path_error> encode_value_path(std::span<const value_step> path) {
  vector<sequence_element> steps;
  steps.reserve(path.size());
  for (const auto& step : path) {
    auto encoded = encode_step(step);
    if (!encoded)
      return unexpected{value_path_error{steps.size(), encoded.error()}};
    steps.push_back({{}, std::move(*encoded)});
  }
  return path_field("caors.path.v1", value::sequence(sequence_mode::positional, steps).value());
}

result<value_path, value_path_error> decode_value_path(const value& document) {
  const auto* root = only_field(document);
  const auto* steps = root && root->name == "caors.path.v1" ? root->content.as_sequence() : nullptr;
  if (!steps || steps->mode != sequence_mode::positional)
    return unexpected{value_path_error{0, path_errc::wrong_kind}};
  value_path path;
  path.reserve(steps->elements.size());
  for (const auto& element : steps->elements) {
    auto step = decode_step(element.content);
    if (!step)
      return unexpected{value_path_error{path.size(), step.error()}};
    path.push_back(std::move(*step));
  }
  return path;
}

result<value, value_path_error> read_path(const value& root, std::span<const value_step> path) {
  const value* current = &root;
  for (std::size_t i = 0; i < path.size(); ++i) {
    auto found = detail::locate_edge(*current, path[i]);
    if (!found)
      return unexpected{value_path_error{i, found.error()}};
    current = found->child;
  }
  return *current;
}

result<value, value_path_error> replace_path(const value& root, std::span<const value_step> path,
                                       value replacement) {
  struct ancestor {
    const value* parent;
    std::size_t index;
  };
  caors::vector<ancestor> parents;
  parents.reserve(path.size());
  const value* current = &root;
  for (std::size_t i = 0; i < path.size(); ++i) {
    auto found = detail::locate_edge(*current, path[i]);
    if (!found)
      return unexpected{value_path_error{i, found.error()}};
    // 集合元素本身就是键，不能沿路径改写其身份。
    if (current->as_set())
      return unexpected{value_path_error{i, path_errc::invalid_key}};
    parents.push_back({current, found->index});
    current = found->child;
  }
  for (auto it = parents.rbegin(); it != parents.rend(); ++it) {
    replacement = rebuild(*it->parent, it->index, std::move(replacement));
  }
  return replacement;
}
} // namespace caors

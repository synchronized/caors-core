// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/path.h"

#include <algorithm>

namespace caors {
namespace {
struct edge {
  const value* child;
  std::size_t index;
};
result<edge, path_errc> locate(const value& parent, const value_step& step) {
  if (auto* field = std::get_if<property_step>(&step)) {
    auto* record = parent.as_record();
    if (!record)
      return unexpected{path_errc::wrong_kind};
    const auto& fields = record->fields;
    auto it = std::ranges::lower_bound(fields, field->name, {}, &record_field::name);
    if (it == fields.end() || it->name != field->name)
      return unexpected{path_errc::missing};
    return edge{&it->content, static_cast<std::size_t>(it - fields.begin())};
  }
  if (auto* index = std::get_if<index_step>(&step)) {
    auto* seq = parent.as_sequence();
    if (!seq || seq->mode != sequence_mode::positional)
      return unexpected{path_errc::wrong_kind};
    if (index->index >= seq->elements.size())
      return unexpected{path_errc::missing};
    return edge{&seq->elements[index->index].content, index->index};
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
    return edge{&it->content, static_cast<std::size_t>(it - seq->elements.begin())};
  }
  if (auto* key = std::get_if<key_step>(&step)) {
    auto* table = parent.as_map();
    if (!table)
      return unexpected{path_errc::wrong_kind};
    if (!key->key.is_map_key())
      return unexpected{path_errc::invalid_key};
    auto it = std::ranges::find(table->entries, key->key, &map_entry::key);
    if (it == table->entries.end())
      return unexpected{path_errc::missing};
    return edge{&it->content, static_cast<std::size_t>(it - table->entries.begin())};
  }
  auto* tagged = parent.as_tagged();
  if (!tagged)
    return unexpected{path_errc::wrong_kind};
  if (tagged->tag != std::get<tagged_step>(step).tag)
    return unexpected{path_errc::tag_mismatch};
  return edge{&tagged->content, 0};
}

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

result<value, value_path_error> read_path(const value& root, std::span<const value_step> path) {
  const value* current = &root;
  for (std::size_t i = 0; i < path.size(); ++i) {
    auto found = locate(*current, path[i]);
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
  containers::vector<ancestor> parents;
  parents.reserve(path.size());
  const value* current = &root;
  for (std::size_t i = 0; i < path.size(); ++i) {
    auto found = locate(*current, path[i]);
    if (!found)
      return unexpected{value_path_error{i, found.error()}};
    parents.push_back({current, found->index});
    current = found->child;
  }
  for (auto it = parents.rbegin(); it != parents.rend(); ++it) {
    replacement = rebuild(*it->parent, it->index, std::move(replacement));
  }
  return replacement;
}
} // namespace caors

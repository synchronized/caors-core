// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/patch.h"

#include <algorithm>

namespace caors {
namespace {

result<std::size_t, path_errc> resolve(const value_sequence& seq, const sequence_selector& source) {
  if (auto* index = std::get_if<index_step>(&source)) {
    if (seq.mode != sequence_mode::positional)
      return unexpected{path_errc::wrong_kind};
    if (index->index >= seq.elements.size())
      return unexpected{path_errc::missing};
    return index->index;
  }
  if (seq.mode != sequence_mode::identified)
    return unexpected{path_errc::wrong_kind};
  auto id = std::get<identity_step>(source).identity;
  if (!id)
    return unexpected{path_errc::invalid_key};
  auto it = std::ranges::find(seq.elements, id, &sequence_element::identity);
  if (it == seq.elements.end())
    return unexpected{path_errc::missing};
  return static_cast<std::size_t>(it - seq.elements.begin());
}

result<std::size_t, path_errc> anchor_index(const value_sequence& seq, sequence_anchor anchor,
                                            std::optional<std::size_t> excluded = {}) {
  using kind = sequence_anchor_kind;
  switch (anchor.kind) {
  case kind::begin:
  case kind::end:
    if (anchor.relative_to)
      return unexpected{path_errc::invalid_key};
    return anchor.kind == kind::begin ? std::size_t{0} : seq.elements.size() - excluded.has_value();
  case kind::before:
  case kind::after: {
    auto at = resolve(seq, identity_step{anchor.relative_to});
    if (!at)
      return unexpected{at.error()};
    if (excluded == *at)
      return unexpected{path_errc::invalid_key};
    // 源位于参照元素左侧时，移出源后参照元素的下标减一。
    if (excluded && *excluded < *at)
      --*at;
    return *at + (anchor.kind == kind::after);
  }
  default:
    return unexpected{path_errc::invalid_key};
  }
}

sequence_selector selector(std::size_t index, const sequence_element& item) {
  if (item.identity)
    return identity_step{item.identity};
  return index_step{index};
}

using edited = result<value, path_errc>;

edited edit(const value& current, const test_value& op, patch_action*) {
  if (current != op.expected)
    return unexpected{path_errc::value_mismatch};
  return current;
}

edited edit(const value& current, const replace_value& op, patch_action* undo) {
  if (undo)
    *undo = replace_value{current};
  return op.content;
}

edited edit(const value& current, const record_insert& op, patch_action* undo) {
  const auto* record = current.as_record();
  if (!record)
    return unexpected{path_errc::wrong_kind};
  auto fields = record->fields;
  auto it = std::ranges::lower_bound(fields, op.field.name, {}, &record_field::name);
  if (it != fields.end() && it->name == op.field.name)
    return unexpected{path_errc::duplicate};
  fields.insert(it, op.field);
  if (undo)
    *undo = record_remove{op.field.name};
  return *value::record(record->type, fields);
}

edited edit(const value& current, const record_remove& op, patch_action* undo) {
  const auto* record = current.as_record();
  if (!record)
    return unexpected{path_errc::wrong_kind};
  auto fields = record->fields;
  auto it = std::ranges::lower_bound(fields, op.name, {}, &record_field::name);
  if (it == fields.end() || it->name != op.name)
    return unexpected{path_errc::missing};
  if (undo)
    *undo = record_insert{*it};
  fields.erase(it);
  return *value::record(record->type, fields);
}

edited edit(const value& current, const sequence_insert& op, patch_action* undo) {
  const auto* seq = current.as_sequence();
  if (!seq)
    return unexpected{path_errc::wrong_kind};
  if (op.index > seq->elements.size())
    return unexpected{path_errc::missing};
  if ((seq->mode == sequence_mode::identified) != static_cast<bool>(op.element.identity))
    return unexpected{path_errc::invalid_key};
  auto elements = seq->elements;
  if (op.element.identity && std::ranges::find(elements, op.element.identity,
                                               &sequence_element::identity) != elements.end())
    return unexpected{path_errc::duplicate};
  elements.insert(elements.begin() + op.index, op.element);
  if (undo)
    *undo = sequence_remove{selector(op.index, op.element)};
  return *value::sequence(seq->mode, elements);
}

edited edit(const value& current, const sequence_remove& op, patch_action* undo) {
  const auto* seq = current.as_sequence();
  if (!seq)
    return unexpected{path_errc::wrong_kind};
  auto source = resolve(*seq, op.source);
  if (!source)
    return unexpected{source.error()};
  auto elements = seq->elements;
  if (undo)
    *undo = sequence_insert{*source, elements[*source]};
  elements.erase(elements.begin() + *source);
  return *value::sequence(seq->mode, elements);
}

edited edit(const value& current, const sequence_move& op, patch_action* undo) {
  const auto* seq = current.as_sequence();
  if (!seq)
    return unexpected{path_errc::wrong_kind};
  auto source = resolve(*seq, op.source);
  if (!source)
    return unexpected{source.error()};
  if (op.destination >= seq->elements.size())
    return unexpected{path_errc::missing};
  if (undo)
    *undo = sequence_move{selector(op.destination, seq->elements[*source]), *source};
  if (*source == op.destination)
    return current;
  auto elements = seq->elements;
  auto item = std::move(elements[*source]);
  elements.erase(elements.begin() + *source);
  elements.insert(elements.begin() + op.destination, std::move(item));
  return *value::sequence(seq->mode, elements);
}

template <typename Op>
  requires(std::same_as<Op, set_insert> || std::same_as<Op, set_remove>)
edited edit(const value& current, const Op& op, patch_action* undo) {
  auto* set = current.as_set();
  if (!set)
    return unexpected{path_errc::wrong_kind};
  if (!op.element.is_map_key())
    return unexpected{path_errc::invalid_key};
  auto elements = set->elements;
  auto it = std::ranges::find(elements, op.element);
  if constexpr (std::same_as<Op, set_insert>) {
    if (it != elements.end())
      return unexpected{path_errc::duplicate};
    elements.push_back(op.element);
    if (undo)
      *undo = set_remove{op.element};
  } else {
    if (it == elements.end())
      return unexpected{path_errc::missing};
    elements.erase(it);
    if (undo)
      *undo = set_insert{op.element};
  }
  return *value::set(elements);
}

edited edit(const value& current, const map_insert& op, patch_action* undo) {
  const auto* map = current.as_map();
  if (!map)
    return unexpected{path_errc::wrong_kind};
  if (!op.entry.key.is_map_key())
    return unexpected{path_errc::invalid_key};
  auto entries = map->entries;
  if (std::ranges::find(entries, op.entry.key, &map_entry::key) != entries.end())
    return unexpected{path_errc::duplicate};
  entries.push_back(op.entry);
  if (undo)
    *undo = map_remove{op.entry.key};
  return *value::map(entries);
}

edited edit(const value& current, const map_remove& op, patch_action* undo) {
  const auto* map = current.as_map();
  if (!map)
    return unexpected{path_errc::wrong_kind};
  if (!op.key.is_map_key())
    return unexpected{path_errc::invalid_key};
  auto entries = map->entries;
  auto it = std::ranges::find(entries, op.key, &map_entry::key);
  if (it == entries.end())
    return unexpected{path_errc::missing};
  if (undo)
    *undo = map_insert{*it};
  entries.erase(it);
  return *value::map(entries);
}

result<value, value_patch_error> apply(const value& root, std::span<const patch_operation> patch,
                                 value_patch* inverse) {
  value candidate = root;
  for (std::size_t i = 0; i < patch.size(); ++i) {
    const auto& op = patch[i];
    auto current = read_path(candidate, op.path);
    if (!current)
      return unexpected{value_patch_error{i, current.error()}};
    patch_action undo;
    auto next = std::visit(
        [&](const auto& action) { return edit(*current, action, inverse ? &undo : nullptr); },
        op.action);
    if (!next)
      return unexpected{value_patch_error{i, {op.path.size(), next.error()}}};
    if (std::holds_alternative<test_value>(op.action))
      continue;
    auto rebuilt = replace_path(candidate, op.path, std::move(*next));
    if (!rebuilt)
      return unexpected{value_patch_error{i, rebuilt.error()}};
    candidate = std::move(*rebuilt);
    if (inverse)
      inverse->push_back({op.path, std::move(undo)});
  }
  return candidate;
}

} // namespace

result<sequence_insert, path_errc> make_sequence_insert(const value& sequence,
                                                        sequence_anchor anchor,
                                                        const sequence_element& element) {
  const auto* seq = sequence.as_sequence();
  if (!seq || seq->mode != sequence_mode::identified)
    return unexpected{path_errc::wrong_kind};
  if (!element.identity)
    return unexpected{path_errc::invalid_key};
  if (std::ranges::find(seq->elements, element.identity, &sequence_element::identity) !=
      seq->elements.end())
    return unexpected{path_errc::duplicate};
  const auto index = anchor_index(*seq, anchor);
  if (!index)
    return unexpected{index.error()};
  return sequence_insert{*index, element};
}

result<sequence_move, path_errc> make_sequence_move(const value& sequence, guid source,
                                                    sequence_anchor anchor) {
  const auto* seq = sequence.as_sequence();
  if (!seq)
    return unexpected{path_errc::wrong_kind};
  const auto from = resolve(*seq, identity_step{source});
  if (!from)
    return unexpected{from.error()};
  const auto destination = anchor_index(*seq, anchor, *from);
  if (!destination)
    return unexpected{destination.error()};
  return sequence_move{identity_step{source}, *destination};
}

result<value, value_patch_error> apply_patch(const value& root, std::span<const patch_operation> patch) {
  return apply(root, patch, nullptr);
}

result<patch_result, value_patch_error> apply_patch_with_inverse(const value& root,
                                                           std::span<const patch_operation> patch) {
  patch_result result;
  auto output = apply(root, patch, &result.inverse);
  if (!output)
    return unexpected{output.error()};
  result.output = std::move(*output);
  std::ranges::reverse(result.inverse);
  return result;
}
} // namespace caors

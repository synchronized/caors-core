// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/builder.h"
#include "../base/utf8.h"
#include "map_key_order.h"

#include <algorithm>

namespace caors {
namespace {
auto field_at(caors::vector<record_field>& fields, std::string_view name) {
  return std::ranges::lower_bound(
      fields, name, {}, [](const record_field& field) { return std::string_view(field.name); });
}

auto key_at(caors::vector<map_entry>& entries, const value& key) {
  return std::ranges::lower_bound(entries, key, detail::map_key_less, &map_entry::key);
}
auto invalid() { return unexpected{error{errc::invalid_argument}}; }
} // namespace

result<void> record_builder::insert(std::string_view name, value content) {
  if (!caors::detail::is_valid_utf8(name))
    return invalid();
  auto pos =
      fields_.empty() || fields_.back().name < name ? fields_.end() : field_at(fields_, name);
  if (pos != fields_.end() && pos->name == name)
    return invalid();
  caors::string owned{name, caors::allocator<char>{fields_.get_allocator()}};
  fields_.insert(pos, record_field{std::move(owned), std::move(content)});
  return {};
}

result<void> record_builder::set(std::string_view name, value content) {
  if (!caors::detail::is_valid_utf8(name))
    return invalid();
  auto pos = field_at(fields_, name);
  if (pos == fields_.end() || pos->name != name)
    return invalid();
  pos->content = std::move(content);
  return {};
}

result<void> record_builder::erase(std::string_view name) {
  auto pos = field_at(fields_, name);
  if (pos == fields_.end() || pos->name != name)
    return invalid();
  fields_.erase(pos);
  return {};
}

result<value> record_builder::build() && {
  auto published = value::record(type_, fields_);
  if (published)
    fields_.clear();
  return published;
}

result<void> sequence_builder::insert(std::size_t index, sequence_element element) {
  if (index > elements_.size() ||
      (mode_ != sequence_mode::identified && mode_ != sequence_mode::positional) ||
      (mode_ == sequence_mode::identified) != static_cast<bool>(element.identity))
    return invalid();
  if (element.identity && std::ranges::find(elements_, element.identity,
                                            &sequence_element::identity) != elements_.end())
    return invalid();
  elements_.insert(elements_.begin() + index, std::move(element));
  return {};
}

result<void> sequence_builder::set(std::size_t index, value content) {
  if (index >= elements_.size())
    return invalid();
  elements_[index].content = std::move(content);
  return {};
}

result<void> sequence_builder::erase(std::size_t index) {
  if (index >= elements_.size())
    return invalid();
  elements_.erase(elements_.begin() + index);
  return {};
}

result<value> sequence_builder::build() && {
  auto published = value::sequence(mode_, elements_);
  if (published)
    elements_.clear();
  return published;
}

result<void> set_builder::insert(value element) {
  if (!element.is_map_key())
    return invalid();
  auto pos = std::ranges::lower_bound(elements_, element, detail::map_key_less);
  if (pos != elements_.end() && *pos == element)
    return invalid();
  elements_.insert(pos, std::move(element));
  return {};
}

result<void> set_builder::erase(const value& element) {
  if (!element.is_map_key())
    return invalid();
  auto pos = std::ranges::lower_bound(elements_, element, detail::map_key_less);
  if (pos == elements_.end() || *pos != element)
    return invalid();
  elements_.erase(pos);
  return {};
}

result<value> set_builder::build() && {
  auto published = value::set(elements_);
  if (published)
    elements_.clear();
  return published;
}

result<void> map_builder::insert(value key, value content) {
  if (!key.is_map_key())
    return invalid();
  auto pos = key_at(entries_, key);
  if (pos != entries_.end() && pos->key == key)
    return invalid();
  entries_.insert(pos, map_entry{std::move(key), std::move(content)});
  return {};
}

result<void> map_builder::set(const value& key, value content) {
  if (!key.is_map_key())
    return invalid();
  auto pos = key_at(entries_, key);
  if (pos == entries_.end() || pos->key != key)
    return invalid();
  pos->content = std::move(content);
  return {};
}

result<void> map_builder::erase(const value& key) {
  if (!key.is_map_key())
    return invalid();
  auto pos = key_at(entries_, key);
  if (pos == entries_.end() || pos->key != key)
    return invalid();
  entries_.erase(pos);
  return {};
}

result<value> map_builder::build() && {
  auto published = value::map(entries_);
  if (published)
    entries_.clear();
  return published;
}
} // namespace caors

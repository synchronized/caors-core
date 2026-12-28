// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/value.h"
#include "../base/utf8.h"
#include "caors/containers/set.h"
#include "map_key_order.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace caors {
namespace {
template <typename T, typename... Args> std::shared_ptr<const T> publish(Args&&... args) {
  return std::allocate_shared<T>(caors::allocator<T>{}, std::forward<Args>(args)...);
}
template <typename Float> bool same_float(Float a, Float b) noexcept {
  return a == b || (std::isnan(a) && std::isnan(b));
}
template <typename Float> std::size_t float_hash(Float v) noexcept {
  return std::isnan(v) ? 0x7fc00000U : std::hash<Float>{}(v);
}
template <class Items, class Projection = std::identity>
bool normalize_keys(Items& items, Projection key = {}) {
  if (!std::ranges::all_of(items, &value::is_map_key, key))
    return false;
  std::ranges::sort(items, detail::map_key_less, key);
  return std::ranges::adjacent_find(items, {}, key) == items.end();
}

void mix(std::size_t& hash, std::size_t part) noexcept {
  hash ^= part + 0x9e3779b9U + (hash << 6) + (hash >> 2);
}
} // namespace

bool value::is_map_key() const noexcept { return is_map_key_kind(kind()); }

result<value> value::text(std::string_view input) {
  if (!caors::detail::is_valid_utf8(input))
    return unexpected{error{errc::invalid_argument}};
  return value{publish<caors::string>(input)};
}

const record_field* value::find_field(std::string_view name) const noexcept {
  const auto* record = as_record();
  if (!record)
    return nullptr;
  const auto field = std::ranges::lower_bound(record->fields, name, {}, &record_field::name);
  return field != record->fields.end() && field->name == name ? &*field : nullptr;
}

result<value> value::record(caors::guid type, std::span<const record_field> fields) {
  for (const auto& field : fields)
    if (!caors::detail::is_valid_utf8(field.name))
      return unexpected{error{errc::invalid_argument}};
  value_record node{type, {fields.begin(), fields.end()}};
  std::ranges::sort(node.fields, {}, &record_field::name);
  if (std::ranges::adjacent_find(node.fields, {}, &record_field::name) != node.fields.end())
    return unexpected{error{errc::invalid_argument}};
  return value{publish<value_record>(std::move(node))};
}

result<value> value::sequence(std::span<const value> values) {
  return value{
      publish<value_sequence>(value_sequence{caors::vector<value>(values.begin(), values.end())})};
}

result<value> value::sequence(sequence_mode mode, std::span<const sequence_element> elements) {
  if (mode != sequence_mode::positional && mode != sequence_mode::identified)
    return unexpected{error{errc::invalid_argument}};
  if (mode == sequence_mode::positional) {
    caors::vector<value> values;
    values.reserve(elements.size());
    for (const auto& item : elements) {
      if (item.identity)
        return unexpected{error{errc::invalid_argument}};
      values.push_back(item.content);
    }
    return value{publish<value_sequence>(value_sequence{std::move(values)})};
  }
  caors::set<caors::guid> ids;
  for (const auto& item : elements) {
    if (!item.identity || !ids.insert(item.identity).second)
      return unexpected{error{errc::invalid_argument}};
  }
  return value{publish<value_sequence>(
      value_sequence{caors::vector<sequence_element>(elements.begin(), elements.end())})};
}

result<value> value::set(std::span<const value> elements) {
  value_set node{{elements.begin(), elements.end()}};
  if (!normalize_keys(node.elements))
    return unexpected{error{errc::invalid_argument}};
  return value{publish<value_set>(std::move(node))};
}

result<value> value::map(std::span<const map_entry> entries) {
  value_map node{{entries.begin(), entries.end()}};
  if (!normalize_keys(node.entries, &map_entry::key))
    return unexpected{error{errc::invalid_argument}};
  return value{publish<value_map>(std::move(node))};
}

result<value> value::tagged(value_tag tag, value content) {
  const auto* global = std::get_if<global_tag>(&tag);
  if (!(global ? global->id : std::get<scoped_tag>(tag).domain))
    return unexpected{error{errc::invalid_argument}};
  return value{publish<tagged_value>(tagged_value{tag, std::move(content)})};
}

bool value::operator==(const value& other) const noexcept {
  if (kind() != other.kind())
    return false;
  switch (kind()) {
  case value_kind::null:
    return true;
  case value_kind::boolean:
    return *get_if<bool>() == *other.get_if<bool>();
  case value_kind::int64:
    return *get_if<std::int64_t>() == *other.get_if<std::int64_t>();
  case value_kind::uint64:
    return *get_if<std::uint64_t>() == *other.get_if<std::uint64_t>();
  case value_kind::float32:
    return same_float(*get_if<float>(), *other.get_if<float>());
  case value_kind::float64:
    return same_float(*get_if<double>(), *other.get_if<double>());
  case value_kind::guid:
    return *get_if<caors::guid>() == *other.get_if<caors::guid>();
  case value_kind::string:
    return as_string() == other.as_string() || *as_string() == *other.as_string();
  case value_kind::binary:
    return std::ranges::equal(get_if<caors::shared_byte_buffer>()->view(),
                              other.get_if<caors::shared_byte_buffer>()->view());
  case value_kind::record:
    return as_record() == other.as_record() || *as_record() == *other.as_record();
  case value_kind::sequence:
    return as_sequence() == other.as_sequence() || *as_sequence() == *other.as_sequence();
  case value_kind::set:
    return as_set() == other.as_set() || *as_set() == *other.as_set();
  case value_kind::map:
    return as_map() == other.as_map() || *as_map() == *other.as_map();
  case value_kind::tagged:
    return as_tagged() == other.as_tagged() || *as_tagged() == *other.as_tagged();
  }
  return false;
}

std::size_t value::hash() const noexcept {
  std::size_t seed = static_cast<std::size_t>(kind());
  switch (kind()) {
  case value_kind::null:
    break;
  case value_kind::boolean:
    mix(seed, *get_if<bool>());
    break;
  case value_kind::int64:
    mix(seed, std::hash<std::int64_t>{}(*get_if<std::int64_t>()));
    break;
  case value_kind::uint64:
    mix(seed, std::hash<std::uint64_t>{}(*get_if<std::uint64_t>()));
    break;
  case value_kind::float32:
    mix(seed, float_hash(*get_if<float>()));
    break;
  case value_kind::float64:
    mix(seed, float_hash(*get_if<double>()));
    break;
  case value_kind::guid:
    mix(seed, caors::guid_hash{}(*get_if<caors::guid>()));
    break;
  case value_kind::string:
    mix(seed, std::hash<std::string_view>{}(*as_string()));
    break;
  case value_kind::binary:
    for (auto b : get_if<caors::shared_byte_buffer>()->view())
      mix(seed, std::to_integer<unsigned>(b));
    break;
  case value_kind::record:
    mix(seed, caors::guid_hash{}(as_record()->type));
    for (const auto& item : as_record()->fields) {
      mix(seed, std::hash<std::string_view>{}(item.name));
      mix(seed, item.content.hash());
    }
    break;
  case value_kind::sequence:
    mix(seed, static_cast<std::size_t>(as_sequence()->mode()));
    for (std::size_t i = 0; i < as_sequence()->size(); ++i) {
      mix(seed, caors::guid_hash{}(*as_sequence()->identity_at(i)));
      mix(seed, (*as_sequence())[i].hash());
    }
    break;
  case value_kind::set:
    for (const auto& e : as_set()->elements)
      mix(seed, e.hash());
    break;
  case value_kind::map:
    for (const auto& item : as_map()->entries) {
      mix(seed, item.key.hash());
      mix(seed, item.content.hash());
    }
    break;
  case value_kind::tagged: {
    const auto& node = *as_tagged();
    mix(seed, node.tag.index());
    if (const auto* tag = std::get_if<global_tag>(&node.tag)) {
      mix(seed, caors::guid_hash{}(tag->id));
    } else {
      const auto scoped = std::get<scoped_tag>(node.tag);
      mix(seed, caors::guid_hash{}(scoped.domain));
      mix(seed, scoped.id);
    }
    mix(seed, node.content.hash());
    break;
  }
  }
  return seed;
}
} // namespace caors

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/plan_set.h"

#include <charconv>

namespace caors::serialization {
namespace {
std::optional<std::size_t> parse_index(std::string_view text) {
  if (text.empty() || (text.size() > 1 && text.front() == '0'))
    return {};
  std::size_t index{};
  auto end = text.data() + text.size();
  auto result = std::from_chars(text.data(), end, index);
  if (result.ec != std::errc{} || result.ptr != end)
    return {};
  return index;
}
} // namespace

result<reference_location> reference_occurrence::locate(reader_node root) const {
  reference_location location;
  const auto invalid = unexpected{error{errc::invalid_field}};
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto& part = path[i];
    if (root.kind() == value_kind::record) {
      auto child = root.find(part);
      if (!child)
        return invalid;
      location.path.emplace_back(property_step{part});
      root = *child;
    } else if (auto tag = root.tag()) {
      // 多态分支使用 $value，局部变体使用十进制分支号。保存完整域。
      auto* local = std::get_if<scoped_tag>(&*tag);
      if (part != "$value" && (!local || parse_index(part) != local->id))
        return invalid;
      location.path.emplace_back(tagged_step{*tag});
      root = *root.content();
    } else {
      auto index = parse_index(part);
      if (!index)
        return invalid;
      auto child = root.at(*index);
      if (!child)
        return invalid;
      if (root.kind() == value_kind::sequence) {
        if (auto identity = root.identity_at(*index); identity && *identity)
          location.path.emplace_back(identity_step{*identity});
        else
          location.path.emplace_back(index_step{*index});
      } else if (root.kind() == value_kind::set) {
        auto element = child->materialize();
        if (!element)
          return unexpected{element.error()};
        location.path.emplace_back(key_step{std::move(*element)});
      } else if (root.kind() == value_kind::map) {
        if (++i == path.size())
          return invalid;
        auto key = root.key_at(*index);
        if (!key)
          return invalid;
        auto materialized = key->materialize();
        if (!materialized)
          return unexpected{materialized.error()};
        location.path.emplace_back(key_step{std::move(*materialized)});
        if (path[i] == "key") {
          location.map_key = true;
          child = key;
        } else if (path[i] != "value")
          return invalid;
      } else
        return invalid;
      root = *child;
    }
  }
  const auto* target = root.get_if<caors::guid>();
  if (!id || !target || *target != id)
    return invalid;
  return location;
}
} // namespace caors::serialization

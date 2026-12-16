// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "keys.h"

namespace caors::meta::detail {
namespace {
template <typename Entry>
std::span<const Entry* const> visible(const caors::vector<const Entry*>& order,
                                      type_id host) noexcept {
  const auto range = std::ranges::equal_range(
      order, host.value(), {}, [](const Entry* entry) { return entry->host.value(); });
  return {range.begin(), range.end()};
}
} // namespace

std::span<const indexed_property* const>
runtime_index::visible_properties(type_id host) const noexcept {
  return visible(property_order, host);
}

std::span<const indexed_method* const> runtime_index::visible_methods(type_id host) const noexcept {
  return visible(method_order, host);
}

const indexed_base* runtime_index::find_base(type_id host, type_id base) const {
  return find_base_path(bases, host, base);
}

const indexed_property* runtime_index::find_property(type_id host, string_name name) const {
  return find_member(properties, host, name);
}

const indexed_method* runtime_index::find_overloads(type_id host, string_name name) const {
  return find_member(methods, host, name);
}
} // namespace caors::meta::detail

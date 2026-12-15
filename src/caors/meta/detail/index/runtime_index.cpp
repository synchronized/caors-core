// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "keys.h"

namespace caors::meta::detail {
namespace {
template <typename Record>
const indexed_member<Record>* find_member(const caors::vector<indexed_member<Record>>& entries,
                                          type_id host, string_name name) {
  const auto key = std::pair{host.value(), name.view()};
  const auto it = std::ranges::lower_bound(entries, key, {}, member_key<Record>);
  return it != entries.end() && member_key(*it) == key ? &*it : nullptr;
}

} // namespace

const indexed_base* runtime_index::find_base(type_id host, type_id base) const {
  return find_base_path(base_paths, host, base);
}

const indexed_property* runtime_index::find_property(type_id host, string_name name) const {
  return find_member(inherited_properties, host, name);
}

const indexed_method* runtime_index::find_overloads(type_id host, string_name name) const {
  return find_member(inherited_methods, host, name);
}
} // namespace caors::meta::detail

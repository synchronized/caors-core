// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "runtime_index.h"
#include <algorithm>
#include <utility>

namespace caors::meta::detail {
// 排序与二分查找必须共用相同的键。
template <typename Record> auto member_key(const indexed_member<Record>& field) {
  return std::pair{field.host.value(), field.name.view()};
}
inline auto base_key(const indexed_base& path) {
  return std::pair{path.host.value(), path.base.value()};
}

inline const indexed_base* find_base_path(std::span<const indexed_base> paths, type_id host,
                                          type_id base) {
  const auto key = std::pair{host.value(), base.value()};
  const auto it = std::ranges::lower_bound(paths, key, {}, base_key);
  return it != paths.end() && base_key(*it) == key ? &*it : nullptr;
}

} // namespace caors::meta::detail

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SET_CONTRACT_H_
#define CAORS_META_CAP_SET_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/detail/keyed_ops.h"

namespace caors::meta::cap {
/** @brief 唯一键容器的原生操作。写入入口可选。 */
struct set_ops : detail::keyed_container_ops {
  bool operator==(const set_ops&) const = default;
  bool (*contains)(const void*, const void*) = nullptr;
  bool (*erase)(void*, const void*) = nullptr;
  bool (*insert)(void*, const void*) = nullptr;
};
struct set;
/** @brief 在宿主所属注册代解析关联类型。 */
struct set_data {
  bool operator==(const set_data&) const = default;
  meta::type (*key_type)(const meta::type&) noexcept = nullptr;
  bool owns_elements = false;
  bool complete_coverage = false;
  /** @brief 取得与当前键映射和比较策略一致的批量操作。 */
  const detail::keyed_bulk_ops* (*select_bulk)(const capability_binding<set>&) = nullptr;
};
template <typename T> struct set_traits;
class set_facade;
template <access> class set_view;
/** @brief 使用原生键等价关系的集合协议。 */
struct set {
  template <typename T> using traits_type = set_traits<T>;
  using ops_type = set_ops;
  using data_type = set_data;
  using facade_type = set_facade;
  template <access A> using view_type = set_view<A>;
  static bool validate(const capability_binding<set>& b) noexcept {
    return b.data.key_type && b.ops.contains && b.ops.visit && b.ops.size;
  }
};
} // namespace caors::meta::cap

#endif

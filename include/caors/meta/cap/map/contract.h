// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_MAP_CONTRACT_H_
#define CAORS_META_CAP_MAP_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/detail/keyed_ops.h"

namespace caors::meta::cap {
/** @brief 唯一键容器的原生操作。写入入口可选。 */
struct map_ops : detail::keyed_container_ops {
  bool operator==(const map_ops&) const = default;
  bool (*contains)(const void*, const void*) = nullptr;
  bool (*erase)(void*, const void*) = nullptr;
  const void* (*find)(const void*, const void*) = nullptr;
  void* (*find_mutable)(void*, const void*) = nullptr;
  bool (*insert)(void*, const void*, void*) = nullptr;
};
/** @brief 在宿主所属注册代解析关联类型。 */
struct map_data {
  bool operator==(const map_data&) const = default;
  meta::type (*key_type)(const meta::type&) noexcept = nullptr;
  meta::type (*mapped_type)(const meta::type&) noexcept = nullptr;
  bool owns_elements = false;
  bool complete_coverage = false;
};
template <typename T> struct map_traits;
class map_facade;
template <access> class map_view;
/** @brief 使用原生键等价关系的映射协议。 */
struct map {
  template <typename T> using traits_type = map_traits<T>;
  using ops_type = map_ops;
  using data_type = map_data;
  using facade_type = map_facade;
  template <access A> using view_type = map_view<A>;
  static bool validate(const capability_binding<map>& b) noexcept {
    return b.data.key_type && b.ops.contains && b.ops.visit && b.ops.size && b.ops.find &&
           b.data.mapped_type;
  }
};
} // namespace caors::meta::cap

#endif

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_ASSOCIATIVE_CONTRACT_H_
#define CAORS_META_CAP_ASSOCIATIVE_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/cap/detail/keyed_ops.h"

namespace caors::meta::cap {
/** @brief 唯一键容器的原生操作。写入入口可选。 */
struct associative_ops : detail::keyed_container_ops {
  bool operator==(const associative_ops&) const = default;
  bool (*contains)(const void*, const void*) = nullptr;
  bool (*erase)(void*, const void*) = nullptr;
  const void* (*find)(const void*, const void*) = nullptr;
  void* (*find_mutable)(void*, const void*) = nullptr;
  bool (*insert)(void*, const void*, void*) = nullptr;
};
struct associative;
/** @brief 在宿主所属注册代解析关联类型。 */
struct associative_data {
  bool operator==(const associative_data&) const = default;
  meta::type (*key_type)(const meta::type&) noexcept = nullptr;
  meta::type (*mapped_type)(const meta::type&) noexcept = nullptr;
  bool owns_elements = false;
  bool complete_coverage = false;
  /** @brief 取得与当前键映射和比较策略一致的批量操作。 */
  const detail::keyed_bulk_ops* (*select_bulk)(const capability_binding<associative>&) = nullptr;
};
template <typename T> struct associative_traits;
class associative_facade;
template <access> class associative_view;
/** @brief 使用原生键等价关系的映射协议。 */
struct associative {
  template <typename T> using traits_type = associative_traits<T>;
  using ops_type = associative_ops;
  using data_type = associative_data;
  using facade_type = associative_facade;
  template <access A> using view_type = associative_view<A>;
  static bool validate(const capability_binding<associative>& b) noexcept {
    return b.data.key_type && b.ops.contains && b.ops.visit && b.ops.size && b.ops.find &&
           b.data.mapped_type;
  }
};
} // namespace caors::meta::cap

#endif

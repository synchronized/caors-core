// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_OPTIONAL_CONTRACT_H_
#define CAORS_META_CAP_OPTIONAL_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"

namespace caors::meta::cap {
/** @brief 可空值的运行期访问表。指针借用只在当前元素寿命内有效。 */
struct optional_ops {
  bool (*has_value)(const void*) = nullptr;
  const void* (*value)(const void*) = nullptr;
  void* (*mutable_value)(void*) = nullptr;
  bool (*emplace)(void*, void*) = nullptr;
  bool (*reset)(void*) = nullptr;
};
/** @brief 在宿主注册代内解析所含类型。 */
struct optional_data {
  meta::type (*value_type)(const meta::type&) noexcept = nullptr;
};
template <typename T> struct optional_traits;
class optional_facade;
template <access> class optional_view;
/** @brief 可空的内联原生值。 */
struct optional {
  template <typename T> using traits_type = optional_traits<T>;
  using ops_type = optional_ops;
  using data_type = optional_data;
  using facade_type = optional_facade;
  template <access A> using view_type = optional_view<A>;
  static bool validate(const capability_binding<optional>& b) noexcept {
    return b.ops.has_value && b.ops.value && b.data.value_type;
  }
};
} // namespace caors::meta::cap

#endif

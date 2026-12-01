// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_VARIANT_CONTRACT_H_
#define CAORS_META_CAP_VARIANT_CONTRACT_H_

#include "caors/meta/cap/access.h"
#include "caors/meta/cap/binding.h"
#include <optional>
namespace caors::meta::cap {
/** @brief 按分支下标操作，空下标表示宿主处于 valueless 状态。 */
struct variant_ops {
  std::optional<std::size_t> (*index)(const void*) = nullptr;
  const void* (*value)(const void*, std::size_t) = nullptr;
  void* (*mutable_value)(void*, std::size_t) = nullptr;
  bool (*emplace)(void*, std::size_t, void*) = nullptr;
};
/** @brief 分支类型可重复，其在所属注册代的描述由下标确定。 */
struct variant_data {
  std::size_t count = 0;
  meta::type (*alternative_type)(const meta::type&, std::size_t) noexcept = nullptr;
};
template <typename T> struct variant_traits;
class variant_facade;
template <access> class variant_view;
/** @brief 具有固定候选类型集的原生分支协议。 */
struct variant {
  template <typename T> using traits_type = variant_traits<T>;
  using ops_type = variant_ops;
  using data_type = variant_data;
  using facade_type = variant_facade;
  template <access A> using view_type = variant_view<A>;
  static bool validate(const capability_binding<variant>& b) noexcept {
    return b.data.count && b.data.alternative_type && b.ops.index && b.ops.value;
  }
};
} // namespace caors::meta::cap

#endif

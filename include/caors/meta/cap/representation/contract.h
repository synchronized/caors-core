// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/meta/cap/binding.h"
#include "caors/meta/value/any_ref.h"
namespace caors::meta::cap {
/** @brief 单步原生值转换，调用成功时返回拥有结果的 Any。两个方向可分别实现。 */
struct representation_ops {
  using convert = result<any> (*)(const const_any_ref&, meta::type,
                                  caors::memory::memory_resource*);
  convert to = nullptr;
  convert from = nullptr;
};
struct representation_data {
  identity::type_id native_id{};
  /** @brief 在相同注册代内取得表达类型。 */
  meta::type (*representation_type)(const meta::type&) noexcept = nullptr;
};
template <typename T> struct representation_traits;
class representation_facade;
/** @brief 类型级的单步表达协议。 */
struct representation {
  template <typename T> using traits_type = representation_traits<T>;
  using ops_type = representation_ops;
  using data_type = representation_data;
  using facade_type = representation_facade;
  static bool validate(const binding<representation>& b) noexcept {
    return (b.ops.to || b.ops.from) && b.data.native_id && b.data.representation_type;
  }
};
} // namespace caors::meta::cap

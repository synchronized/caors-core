// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_WRAPPER_TRAITS_H_
#define CAORS_META_CAP_WRAPPER_TRAITS_H_

namespace caors::meta::cap {

/** @brief 供反射查询的包装形态；持久化策略由序列化 Plan 选择。 */
enum class wrapper_semantics {
  none,
  inline_value,
  unsupported,
};

/** @brief C++ wrapper 类型到 meta 类型语义的映射。 */
template <typename T> struct wrapper_traits {
  static constexpr bool is_wrapper = false;
  static constexpr bool nullable = false;
  static constexpr wrapper_semantics semantics = wrapper_semantics::none;
};

} // namespace caors::meta::cap

#endif

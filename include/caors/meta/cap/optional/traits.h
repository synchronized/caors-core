// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 可空值的强类型扩展点，启用时声明宿主与元素类型。 */
template <typename T> struct optional_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

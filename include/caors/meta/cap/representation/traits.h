// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 领域表达适配，启用时声明 value_type、representation_type 及至少一个转换方向。 */
template <typename T> struct representation_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

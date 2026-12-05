// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 启用的适配提供 value_type、number_type、scoped、read、in_range 及可选 write。 */
template <typename T> struct enumeration_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {

/** @brief variant-like 类型语义 traits。 */
template <typename T> struct variant_traits {
  static constexpr bool enabled = false;
  static constexpr bool is_variant = false;
};

} // namespace caors::meta::cap

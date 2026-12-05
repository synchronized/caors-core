// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 独占所有者协议的原生适配点。 */
template <typename T> struct owned_object_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 稳定元素身份的强类型适配扩展点。 */
template <typename T> struct sequence_identity_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

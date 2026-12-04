// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 单 GUID 引用的领域适配。启用时声明 value_type、domain_type、target_type 和 read，可选
 * write。 */
template <typename T> struct identity_reference_traits {
  static constexpr bool enabled = false;
};
} // namespace caors::meta::cap

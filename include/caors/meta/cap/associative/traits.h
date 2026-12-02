// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_ASSOCIATIVE_TRAITS_H_
#define CAORS_META_CAP_ASSOCIATIVE_TRAITS_H_

namespace caors::meta::cap {

/** @brief 关联容器类型语义 traits。 */
template <typename T> struct associative_traits {
  static constexpr bool enabled = false;
  static constexpr bool is_associative = false;
};

} // namespace caors::meta::cap

#endif

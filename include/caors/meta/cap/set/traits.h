// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SET_TRAITS_H_
#define CAORS_META_CAP_SET_TRAITS_H_

namespace caors::meta::cap {

/** @brief 集合容器类型语义 traits。 */
template <typename T> struct set_traits {
  static constexpr bool enabled = false;
  static constexpr bool is_set = false;
};

} // namespace caors::meta::cap

#endif

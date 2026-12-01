// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_TUPLE_TRAITS_H_
#define CAORS_META_CAP_TUPLE_TRAITS_H_

namespace caors::meta::cap {

/** @brief tuple-like 类型语义 traits。 */
template <typename T> struct tuple_traits {
  static constexpr bool is_tuple = false;
};

} // namespace caors::meta::cap

#endif

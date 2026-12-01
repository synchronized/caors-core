// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_PAIR_TRAITS_H_
#define CAORS_META_CAP_PAIR_TRAITS_H_

namespace caors::meta::cap {

/** @brief 二元组类型语义 traits。 */
template <typename T> struct pair_traits {
  static constexpr bool is_pair = false;
};

} // namespace caors::meta::cap

#endif

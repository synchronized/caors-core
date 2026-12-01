// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_TRAITS_H_
#define CAORS_META_CAP_SEQUENCE_TRAITS_H_

namespace caors::meta::cap {

/** @brief 顺序容器类型语义 traits。 */
template <typename T> struct sequence_traits {
  static constexpr bool enabled = false;
};

} // namespace caors::meta::cap

#endif

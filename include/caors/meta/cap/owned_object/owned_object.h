// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/owned_object.h"
#include "caors/meta/cap/owned_object/traits.h"

namespace caors::meta::cap {
/** @brief Core 独占句柄的适配；移动只转移所有权，借用指向完整对象。 */
template <typename T> struct owned_object_traits<caors::owned_object<T>> {
  using value_type = caors::owned_object<T>;
  using base_type = T;
  static constexpr bool enabled = !std::is_volatile_v<T>;
  static void reset(value_type& h) noexcept { h.reset(); }
  static void install(value_type& target, value_type& candidate) noexcept {
    target = std::move(candidate);
  }
};
} // namespace caors::meta::cap

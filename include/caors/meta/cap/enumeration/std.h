// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/enumeration/traits.h"
#include <cstdint>
#include <limits>
#include <type_traits>

namespace caors::meta::cap {
/** @brief C++ 原生枚举；非作用域枚举只接受本绑定已声明的值。 */
template <typename T>
  requires std::is_enum_v<T>
struct enumeration_traits<T> {
  using value_type = T;
  using underlying = std::underlying_type_t<T>;
  using number_type = std::conditional_t<std::is_signed_v<underlying>, std::int64_t, std::uint64_t>;
  static constexpr bool enabled = sizeof(underlying) <= sizeof(number_type);
  static constexpr bool scoped = !std::is_convertible_v<T, underlying>;
  static number_type read(T value) noexcept { return static_cast<number_type>(value); }
  static bool in_range(number_type value) noexcept {
    return value >= std::numeric_limits<underlying>::min() &&
           value <= std::numeric_limits<underlying>::max();
  }
  static void write(T& target, number_type value) noexcept { target = static_cast<T>(value); }
};
} // namespace caors::meta::cap

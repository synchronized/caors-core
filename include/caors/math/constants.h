// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/types.h"

namespace caors::math {

/** @brief CAORS 右手世界坐标系中的六个单位方向。 */
namespace direction {
inline constexpr vec3 right{1, 0, 0};    ///< 向右，+X。
inline constexpr vec3 left{-1, 0, 0};    ///< 向左，-X。
inline constexpr vec3 up{0, 1, 0};       ///< 向上，+Y。
inline constexpr vec3 down{0, -1, 0};    ///< 向下，-Y。
inline constexpr vec3 forward{0, 0, -1}; ///< 向前，-Z。
inline constexpr vec3 backward{0, 0, 1}; ///< 向后，+Z。
} // namespace direction

template <typename T>
inline constexpr T pi_v = static_cast<T>(3.141592653589793238462643383279502884);

/** @brief 单精度圆周率。 */
inline constexpr float pi = pi_v<float>;

/** @brief 单精度半圆周率。 */
inline constexpr float half_pi = pi * 0.5F;

/** @brief 单精度二倍圆周率。 */
inline constexpr float two_pi = pi * 2.0F;

/** @brief 角度转弧度。 */
template <typename T> [[nodiscard]] constexpr T radians(T degrees) noexcept {
  return degrees * (pi_v<T> / T{180});
}

/** @brief 弧度转角度。 */
template <typename T> [[nodiscard]] constexpr T degrees(T radians) noexcept {
  return radians * (T{180} / pi_v<T>);
}

} // namespace caors::math

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

namespace caors::math {

/** @brief 三维射线。沿非零方向取点 origin + t * direction，t 从零开始。 */
template <typename T> struct ray_t {
  using value_type = T;

  vec3_t<T> origin{0};
  vec3_t<T> direction{T{}, T{}, T{1}};
};

using rayf = ray_t<float>;
using ray = rayf;
using dray = ray_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(ray_t<T> lhs, ray_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.origin, rhs.origin) && detail::vector_equal(lhs.direction, rhs.direction);
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(ray_t<T> lhs, ray_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.origin, rhs.origin, epsilon) &&
         nearly_equal(lhs.direction, rhs.direction, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(ray_t<T> lhs, ray_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

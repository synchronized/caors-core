// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

namespace caors::math {

/** @brief 三维闭球，半径须非负。零半径表示一个点。 */
template <typename T> struct sphere_t {
  using value_type = T;

  vec3_t<T> center{0};
  T radius{};
};

using spheref = sphere_t<float>;
using sphere = spheref;
using dsphere = sphere_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(sphere_t<T> lhs, sphere_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.center, rhs.center) && lhs.radius == rhs.radius;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(sphere_t<T> lhs, sphere_t<U> rhs) noexcept {
  if (!(lhs.radius >= 0 && rhs.radius >= 0))
    return false;
  const common_scalar_t<T, U> radius = lhs.radius + rhs.radius;
  using vector_type = vec3_t<common_scalar_t<T, U>>;
  return length_squared(vector_type{lhs.center} - vector_type{rhs.center}) <= radius * radius;
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(sphere_t<T> lhs, sphere_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.center, rhs.center, epsilon) &&
         nearly_equal(lhs.radius, rhs.radius, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(sphere_t<T> lhs, sphere_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

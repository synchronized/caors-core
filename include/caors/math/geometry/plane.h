// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

namespace caors::math {

/** @brief 三维平面模板，满足 `math::dot(normal, point) + distance = 0`。 */
template <typename T> struct plane_t {
  using value_type = T;

  vec3_t<T> normal{T{}, T{1}, T{}};
  T distance{};

  [[nodiscard]] static plane_t from_point_normal(vec3_t<T> point, vec3_t<T> normal) noexcept {
    const vec3_t<T> unit_normal = normalized(normal);
    return {unit_normal, -math::dot(unit_normal, point)};
  }

  template <typename U>
  [[nodiscard]] constexpr common_scalar_t<T, U> signed_distance(vec3_t<U> point) const noexcept {
    return math::dot(normal, point) + distance;
  }
};

using planef = plane_t<float>;
using plane = planef;
using dplane = plane_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(plane_t<T> lhs, plane_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.normal, rhs.normal) && lhs.distance == rhs.distance;
}

template <typename T> [[nodiscard]] inline plane_t<T> normalized(plane_t<T> value) noexcept {
  const auto normal_length = math::length(value.normal);
  return normal_length > T{} ? plane_t<T>{value.normal / normal_length,
                                          static_cast<T>(value.distance / normal_length)}
                             : value;
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(plane_t<T> lhs, plane_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.normal, rhs.normal, epsilon) &&
         nearly_equal(lhs.distance, rhs.distance, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(plane_t<T> lhs, plane_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

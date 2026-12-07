// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/types.h"

#include <cmath>
#include <optional>
#include <type_traits>

namespace caors::math {

namespace detail {
// 组合几何类型允许跨标量类型比较，沿用各分量的算术比较规则。
template <glm::length_t L, typename T, typename U>
[[nodiscard]] constexpr bool vector_equal(const glm::vec<L, T>& lhs,
                                          const glm::vec<L, U>& rhs) noexcept {
  using scalar = common_scalar_t<T, U>;
  return glm::vec<L, scalar>{lhs} == glm::vec<L, scalar>{rhs};
}
} // namespace detail

using glm::cross;
using glm::dot;
using glm::length;

/** @brief 整数向量的点积。 */
template <glm::length_t L, typename T, glm::qualifier Q>
  requires std::is_integral_v<T>
[[nodiscard]] constexpr T dot(const glm::vec<L, T, Q>& lhs, const glm::vec<L, T, Q>& rhs) noexcept {
  T result{};
  for (glm::length_t i = 0; i < L; ++i)
    result += lhs[i] * rhs[i];
  return result;
}

template <typename T, glm::qualifier Q>
  requires std::is_integral_v<T>
[[nodiscard]] constexpr auto cross(const glm::vec<3, T, Q>& lhs,
                                   const glm::vec<3, T, Q>& rhs) noexcept {
  return glm::vec<3, T, Q>{lhs.y * rhs.z - lhs.z * rhs.y, lhs.z * rhs.x - lhs.x * rhs.z,
                           lhs.x * rhs.y - lhs.y * rhs.x};
}

/** @brief 按共同标量类型计算混合精度点积。 */
template <glm::length_t L, typename T, typename U>
  requires(!std::is_same_v<T, U>)
[[nodiscard]] constexpr auto dot(const glm::vec<L, T>& lhs, const glm::vec<L, U>& rhs) noexcept {
  using vector_type = glm::vec<L, common_scalar_t<T, U>>;
  return math::dot(vector_type{lhs}, vector_type{rhs});
}

template <typename T, typename U>
  requires(!std::is_same_v<T, U>)
[[nodiscard]] constexpr auto cross(vec3_t<T> lhs, vec3_t<U> rhs) noexcept {
  using vector_type = vec3_t<common_scalar_t<T, U>>;
  return math::cross(vector_type{lhs}, vector_type{rhs});
}

template <glm::length_t L, typename T>
[[nodiscard]] constexpr auto length_squared(const glm::vec<L, T>& value) noexcept {
  return math::dot(value, value);
}

template <glm::length_t L, typename T, glm::qualifier Q>
  requires std::is_integral_v<T>
[[nodiscard]] inline double length(const glm::vec<L, T, Q>& value) noexcept {
  return glm::length(glm::vec<L, double, Q>{value});
}

/** @brief 返回单位向量，零长度输入返回零向量。整数向量以双精度计算结果。 */
template <glm::length_t L, typename T>
[[nodiscard]] inline auto normalized(const glm::vec<L, T>& value) noexcept {
  const auto magnitude = math::length(value);
  using vector_type = glm::vec<L, std::remove_const_t<decltype(magnitude)>>;
  return magnitude > 0 ? vector_type{value} / magnitude : vector_type{0};
}

/** @brief 返回浮点向量的单位方向。零向量或任一非有限分量返回空。 */
template <glm::length_t L, typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<glm::vec<L, T>>
try_normalize(const glm::vec<L, T>& value) noexcept {
  T scale{};
  for (glm::length_t i = 0; i < L; ++i) {
    if (!std::isfinite(value[i]))
      return std::nullopt;
    const T magnitude = std::abs(value[i]);
    if (magnitude > scale)
      scale = magnitude;
  }
  if (scale == T{})
    return std::nullopt;

  // 将最大绝对分量缩放到 1，避免平方和溢出或全部下溢成零。
  glm::vec<L, T> scaled{};
  for (glm::length_t i = 0; i < L; ++i)
    scaled[i] = value[i] / scale;
  return scaled / glm::length(scaled);
}

template <typename T>
  requires std::is_arithmetic_v<T>
[[nodiscard]] constexpr T abs(T value) noexcept {
  return value < T{} ? -value : value;
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(T lhs, U rhs, E epsilon) noexcept {
  return abs(lhs - rhs) <= epsilon;
}

template <typename T, typename U> [[nodiscard]] constexpr bool nearly_equal(T lhs, U rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(vec2_t<T> lhs, vec2_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.x, rhs.x, epsilon) && nearly_equal(lhs.y, rhs.y, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(vec2_t<T> lhs, vec2_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(vec3_t<T> lhs, vec3_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.x, rhs.x, epsilon) && nearly_equal(lhs.y, rhs.y, epsilon) &&
         nearly_equal(lhs.z, rhs.z, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(vec3_t<T> lhs, vec3_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(vec4_t<T> lhs, vec4_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.x, rhs.x, epsilon) && nearly_equal(lhs.y, rhs.y, epsilon) &&
         nearly_equal(lhs.z, rhs.z, epsilon) && nearly_equal(lhs.w, rhs.w, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(vec4_t<T> lhs, vec4_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

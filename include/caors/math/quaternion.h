// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <glm/gtc/quaternion.hpp>

namespace caors::math {

using glm::conjugate;
using glm::dot;
using glm::length;
/** @brief 对单位四元数做最短弧球面插值，参数从 0 到 1。 */
using glm::slerp;

template <typename T, typename U>
  requires(!std::is_same_v<T, U>)
[[nodiscard]] constexpr common_scalar_t<T, U> dot(quat_t<T> lhs, quat_t<U> rhs) noexcept {
  using result_type = quat_t<common_scalar_t<T, U>>;
  return glm::dot(result_type{lhs}, result_type{rhs});
}

template <typename T> [[nodiscard]] constexpr T length_squared(const quat_t<T>& value) noexcept {
  return glm::dot(value, value);
}

/** @brief 归一化旋转四元数，零长度输入返回单位旋转。 */
template <typename T> [[nodiscard]] inline quat_t<T> normalized(const quat_t<T>& value) noexcept {
  return glm::normalize(value);
}

/** @brief 返回单位旋转四元数。四个分量全零或任一分量非有限时返回空。 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<quat_t<T>> try_normalize(const quat_t<T>& value) noexcept {
  const auto unit = try_normalize(vec4_t<T>{value.x, value.y, value.z, value.w});
  if (!unit)
    return std::nullopt;
  return quat_t<T>{unit->w, unit->x, unit->y, unit->z};
}

/** @brief 对两个单位四元数做最短弧归一化线性插值，参数须位于 [0, 1]。 */
template <typename T>
[[nodiscard]] inline quat_t<T> nlerp(const quat_t<T>& from, const quat_t<T>& to, T t) noexcept {
  const auto end = glm::dot(from, to) < T{0} ? -to : to;
  return glm::normalize(glm::lerp(from, end, t));
}

/** @brief 归一化四元数后旋转三维向量。 */
template <typename T>
[[nodiscard]] inline vec3_t<T> rotate(const quat_t<T>& rotation, const vec3_t<T>& value) noexcept {
  return normalized(rotation) * value;
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(quat_t<T> lhs, quat_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.x, rhs.x, epsilon) && nearly_equal(lhs.y, rhs.y, epsilon) &&
         nearly_equal(lhs.z, rhs.z, epsilon) && nearly_equal(lhs.w, rhs.w, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(quat_t<T> lhs, quat_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

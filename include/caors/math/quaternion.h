// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/vector.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>

namespace caors::math {

/** @brief 右手系外旋，依次绕固定 X、Y、Z 轴旋转，输入为各轴弧度。
 * 列向量下合成为 qz * qy * qx。非有限输入返回空，不保存编辑器角度状态。
 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<quat_t<T>> try_from_euler_xyz(vec3_t<T> radians) noexcept {
  if (!std::isfinite(radians.x) || !std::isfinite(radians.y) || !std::isfinite(radians.z))
    return std::nullopt;
  const auto x = glm::angleAxis(radians.x, vec3_t<T>{1, 0, 0});
  const auto y = glm::angleAxis(radians.y, vec3_t<T>{0, 1, 0});
  const auto z = glm::angleAxis(radians.z, vec3_t<T>{0, 0, 1});
  return glm::normalize(z * y * x);
}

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

/**
 * @brief 归一化后按单位四元数的最短弦长比较旋转，q 与 -q 等价。
 * 零四元数、非有限输入或负容差返回 false。容差无量纲，不是旋转角。
 */
template <typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline bool rotation_equivalent(const quat_t<T>& lhs, const quat_t<T>& rhs,
                                              T tolerance = static_cast<T>(0.00001)) noexcept {
  if (!std::isfinite(tolerance) || tolerance < 0)
    return false;
  const auto a = try_normalize(lhs);
  const auto b = try_normalize(rhs);
  if (!a || !b)
    return false;
  const auto delta = glm::dot(*a, *b) < 0 ? *a + *b : *a - *b;
  return std::hypot(std::hypot(delta.x, delta.y), std::hypot(delta.z, delta.w)) <= tolerance;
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

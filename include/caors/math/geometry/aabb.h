// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/functions.h"
#include "caors/math/matrix.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <type_traits>

namespace caors::math {

namespace detail {

template <typename T> [[nodiscard]] inline bool finite_vector(const vec3_t<T>& v) noexcept {
  // 整数分量始终有限，避免旧版 UCRT 将整数传给浮点分类重载。
  if constexpr (std::is_integral_v<T>)
    return true;
  else
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace detail

/** @brief 三维轴对齐包围盒模板，使用最小点和最大点表示。 */
template <typename T> struct aabb_t {
  using value_type = T;

  vec3_t<T> min{0};
  vec3_t<T> max{0};

  /** @brief 创建显式空盒，适合作为累积包围盒的初值。 */
  [[nodiscard]] static constexpr aabb_t empty() noexcept {
    return {vec3_t<T>{1}, vec3_t<T>{0}};
  }

  /** @brief 任一轴的下界大于上界时为空盒。相等的边界包含该坐标。 */
  [[nodiscard]] constexpr bool is_empty() const noexcept {
    return min.x > max.x || min.y > max.y || min.z > max.z;
  }

  [[nodiscard]] static constexpr aabb_t from_center_size(vec3_t<T> center,
                                                         vec3_t<T> size) noexcept {
    const vec3_t<T> half_size = size / T{2};
    return {center - half_size, center + half_size};
  }

  /** @brief 返回各轴尺寸，空盒返回零向量。 */
  [[nodiscard]] constexpr vec3_t<T> size() const noexcept {
    return is_empty() ? vec3_t<T>{0} : max - min;
  }

  /** @brief 返回中心点，空盒返回零向量。 */
  [[nodiscard]] constexpr vec3_t<T> center() const noexcept {
    return is_empty() ? vec3_t<T>{0} : (min + max) / T{2};
  }

  [[nodiscard]] constexpr bool contains(vec3_t<T> point) const noexcept {
    return point.x >= min.x && point.y >= min.y && point.z >= min.z && point.x <= max.x &&
           point.y <= max.y && point.z <= max.z;
  }
};

using aabbf = aabb_t<float>;
using aabb = aabbf;
using daabb = aabb_t<double>;
using iaabb = aabb_t<std::int32_t>;

/** @brief 判断点是否位于闭包围盒内，比较时使用公共标量精度。 */
template <typename T, typename U>
[[nodiscard]] constexpr bool contains(const aabb_t<T>& box, vec3_t<U> point) noexcept {
  return point.x >= box.min.x && point.x <= box.max.x && point.y >= box.min.y &&
         point.y <= box.max.y && point.z >= box.min.z && point.z <= box.max.z;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(aabb_t<T> lhs, aabb_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.min, rhs.min) && detail::vector_equal(lhs.max, rhs.max);
}

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(aabb_t<T> lhs, aabb_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.min, rhs.min, epsilon) && nearly_equal(lhs.max, rhs.max, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(aabb_t<T> lhs, aabb_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(aabb_t<T> lhs, aabb_t<U> rhs) noexcept {
  if (lhs.is_empty() || rhs.is_empty())
    return false;
  return lhs.min.x <= rhs.max.x && lhs.max.x >= rhs.min.x && lhs.min.y <= rhs.max.y &&
         lhs.max.y >= rhs.min.y && lhs.min.z <= rhs.max.z && lhs.max.z >= rhs.min.z;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool contains(aabb_t<T> bounds, aabb_t<U> other) noexcept {
  return other.is_empty() ||
         (bounds.min.x <= other.min.x && bounds.max.x >= other.max.x &&
          bounds.min.y <= other.min.y && bounds.max.y >= other.max.y &&
          bounds.min.z <= other.min.z && bounds.max.z >= other.max.z);
}

template <typename T, typename U>
[[nodiscard]] constexpr aabb_t<common_scalar_t<T, U>> merge(aabb_t<T> lhs, aabb_t<U> rhs) noexcept {
  using box = aabb_t<common_scalar_t<T, U>>;
  using vector = vec3_t<common_scalar_t<T, U>>;
  if (lhs.is_empty())
    return rhs.is_empty() ? box::empty() : box{vector{rhs.min}, vector{rhs.max}};
  if (rhs.is_empty())
    return {vector{lhs.min}, vector{lhs.max}};
  return {math::min(lhs.min, rhs.min), math::max(lhs.max, rhs.max)};
}

template <typename T, typename U>
[[nodiscard]] constexpr aabb_t<common_scalar_t<T, U>> expanded(aabb_t<T> bounds,
                                                               vec3_t<U> point) noexcept {
  if (bounds.is_empty()) {
    const vec3_t<common_scalar_t<T, U>> first{point};
    return {first, first};
  }
  return {math::min(bounds.min, point), math::max(bounds.max, point)};
}

/** @brief 用有限仿射矩阵变换包围盒，返回轴对齐的世界包围盒，空盒仍为空。 */
template <typename T, typename U>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr aabb_t<common_scalar_t<T, U>> transform_aabb(const mat4_t<T>& matrix,
                                                                     aabb_t<U> bounds) noexcept {
  using scalar = common_scalar_t<T, U>;
  using vector = vec3_t<scalar>;
  if (bounds.is_empty())
    return aabb_t<scalar>::empty();

  // 仿射变换的每个输出分量都是线性的，各输入轴可独立选择贡献最小或最大的端点。
  vector lower[3], upper[3];
  for (glm::length_t i = 0; i < 3; ++i) {
    const vector axis{matrix[i]};
    const vector a = axis * static_cast<scalar>(bounds.min[i]);
    const vector b = axis * static_cast<scalar>(bounds.max[i]);
    lower[i] = math::min(a, b);
    upper[i] = math::max(a, b);
  }
  const vector offset{matrix[3]};
  return {(lower[0] + lower[1]) + (lower[2] + offset),
          (upper[0] + upper[1]) + (upper[2] + offset)};
}

/** @brief 拒绝非仿射、非有限输入及溢出的结果。有限空盒返回有效空盒，允许奇异仿射。 */
template <typename T, typename U>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<aabb_t<common_scalar_t<T, U>>>
try_transform_aabb(const mat4_t<T>& matrix, aabb_t<U> bounds) noexcept {
  for (glm::length_t i = 0; i < 4; ++i) {
    for (glm::length_t j = 0; j < 4; ++j)
      if (!std::isfinite(matrix[i][j]))
        return std::nullopt;
    if (matrix[i][3] != (i == 3 ? T{1} : T{0}))
      return std::nullopt;
  }
  const auto finite = [](const auto& box) {
    return detail::finite_vector(box.min) && detail::finite_vector(box.max);
  };
  if (!finite(bounds))
    return std::nullopt;
  const auto result = transform_aabb(matrix, bounds);
  if (!finite(result))
    return std::nullopt;
  return result;
}

} // namespace caors::math

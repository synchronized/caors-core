// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/aabb.h"
#include "caors/math/functions.h"
#include "caors/math/matrix.h"

namespace caors::math {

/** @brief 三维射线模板。 */
template <typename T> struct ray_t {
  using value_type = T;

  vec3_t<T> origin{0};
  vec3_t<T> direction{T{}, T{}, T{1}};
};

/** @brief 三维球体模板。 */
template <typename T> struct sphere_t {
  using value_type = T;

  vec3_t<T> center{0};
  T radius{};
};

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

/** @brief 三维视锥体模板，平面朝向可见区域内部。 */
template <typename T> struct frustum_t {
  using value_type = T;
  using plane_type = plane_t<T>;

  plane_type left{};
  plane_type right{};
  plane_type bottom{};
  plane_type top{};
  plane_type near_plane{};
  plane_type far_plane{};
};

/** @brief 六个裁剪面对包围盒的保守分类，边界属于视锥。 */
enum class containment {
  outside,      ///< 空盒，或整个盒都在某个裁剪面外。
  intersecting, ///< 六个面无法剔除该盒，且盒有部分位于裁剪面外。
  inside,       ///< 整个非空盒均在视锥内。
};

using rayf = ray_t<float>;
using ray = rayf;
using dray = ray_t<double>;

using spheref = sphere_t<float>;
using sphere = spheref;
using dsphere = sphere_t<double>;

using planef = plane_t<float>;
using plane = planef;
using dplane = plane_t<double>;

using frustumf = frustum_t<float>;
using frustum = frustumf;
using dfrustum = frustum_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(ray_t<T> lhs, ray_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.origin, rhs.origin) && detail::vector_equal(lhs.direction, rhs.direction);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(sphere_t<T> lhs, sphere_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.center, rhs.center) && lhs.radius == rhs.radius;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(plane_t<T> lhs, plane_t<U> rhs) noexcept {
  return detail::vector_equal(lhs.normal, rhs.normal) && lhs.distance == rhs.distance;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(frustum_t<T> lhs, frustum_t<U> rhs) noexcept {
  return lhs.left == rhs.left && lhs.right == rhs.right && lhs.bottom == rhs.bottom &&
         lhs.top == rhs.top && lhs.near_plane == rhs.near_plane && lhs.far_plane == rhs.far_plane;
}

template <typename T> [[nodiscard]] inline plane_t<T> normalized(plane_t<T> value) noexcept {
  const auto normal_length = math::length(value.normal);
  return normal_length > T{} ? plane_t<T>{value.normal / normal_length,
                                          static_cast<T>(value.distance / normal_length)}
                             : value;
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

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(sphere_t<T> lhs, sphere_t<U> rhs) noexcept {
  const common_scalar_t<T, U> radius = lhs.radius + rhs.radius;
  using vector_type = vec3_t<common_scalar_t<T, U>>;
  return length_squared(vector_type{lhs.center} - vector_type{rhs.center}) <= radius * radius;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(plane_t<T> value, sphere_t<U> bounds) noexcept {
  return abs(value.signed_distance(bounds.center)) <= bounds.radius;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool contains(frustum_t<T> bounds, vec3_t<U> point) noexcept {
  return bounds.left.signed_distance(point) >= common_scalar_t<T, U>{} &&
         bounds.right.signed_distance(point) >= common_scalar_t<T, U>{} &&
         bounds.bottom.signed_distance(point) >= common_scalar_t<T, U>{} &&
         bounds.top.signed_distance(point) >= common_scalar_t<T, U>{} &&
         bounds.near_plane.signed_distance(point) >= common_scalar_t<T, U>{} &&
         bounds.far_plane.signed_distance(point) >= common_scalar_t<T, U>{};
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(frustum_t<T> bounds, sphere_t<U> value) noexcept {
  return bounds.left.signed_distance(value.center) >= -value.radius &&
         bounds.right.signed_distance(value.center) >= -value.radius &&
         bounds.bottom.signed_distance(value.center) >= -value.radius &&
         bounds.top.signed_distance(value.center) >= -value.radius &&
         bounds.near_plane.signed_distance(value.center) >= -value.radius &&
         bounds.far_plane.signed_distance(value.center) >= -value.radius;
}

/** @brief 按六个内向半空间分类。位于视锥棱角附近的候选盒可能需要进一步求交。 */
template <typename T, typename U>
[[nodiscard]] constexpr containment classify(const frustum_t<T>& bounds,
                                             const aabb_t<U>& value) noexcept {
  if (value.is_empty())
    return containment::outside;
  containment result = containment::inside;
  const plane_t<T>* planes[] = {&bounds.left, &bounds.right, &bounds.bottom,
                                &bounds.top, &bounds.near_plane, &bounds.far_plane};
  for (const auto* plane : planes) {
    const auto& n = plane->normal;
    const vec3_t<U> positive{n.x >= 0 ? value.max.x : value.min.x,
                             n.y >= 0 ? value.max.y : value.min.y,
                             n.z >= 0 ? value.max.z : value.min.z};
    if (plane->signed_distance(positive) < 0)
      return containment::outside;
    if (result == containment::inside) {
      const vec3_t<U> negative{n.x >= 0 ? value.min.x : value.max.x,
                               n.y >= 0 ? value.min.y : value.max.y,
                               n.z >= 0 ? value.min.z : value.max.z};
      if (plane->signed_distance(negative) < 0)
        result = containment::intersecting;
    }
  }
  return result;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(frustum_t<T> bounds, aabb_t<U> value) noexcept {
  return classify(bounds, value) != containment::outside;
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

template <typename T, typename U, typename E>
[[nodiscard]] constexpr bool nearly_equal(frustum_t<T> lhs, frustum_t<U> rhs, E epsilon) noexcept {
  return nearly_equal(lhs.left, rhs.left, epsilon) && nearly_equal(lhs.right, rhs.right, epsilon) &&
         nearly_equal(lhs.bottom, rhs.bottom, epsilon) && nearly_equal(lhs.top, rhs.top, epsilon) &&
         nearly_equal(lhs.near_plane, rhs.near_plane, epsilon) &&
         nearly_equal(lhs.far_plane, rhs.far_plane, epsilon);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool nearly_equal(frustum_t<T> lhs, frustum_t<U> rhs) noexcept {
  using epsilon_type = common_scalar_t<T, U>;
  return nearly_equal(lhs, rhs, static_cast<epsilon_type>(0.00001));
}

} // namespace caors::math

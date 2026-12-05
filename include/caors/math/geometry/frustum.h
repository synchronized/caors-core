// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/geometry/aabb.h"
#include "caors/math/geometry/plane.h"

namespace caors::math {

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

using frustumf = frustum_t<float>;
using frustum = frustumf;
using dfrustum = frustum_t<double>;

template <typename T, typename U>
[[nodiscard]] constexpr bool operator==(frustum_t<T> lhs, frustum_t<U> rhs) noexcept {
  return lhs.left == rhs.left && lhs.right == rhs.right && lhs.bottom == rhs.bottom &&
         lhs.top == rhs.top && lhs.near_plane == rhs.near_plane && lhs.far_plane == rhs.far_plane;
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

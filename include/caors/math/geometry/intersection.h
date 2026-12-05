// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/geometry/frustum.h"
#include "caors/math/geometry/sphere.h"
#include "caors/math/geometry/ray.h"
#include "caors/math/geometry/triangle.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace caors::math {

/** @brief 射线的最早命中参数。只有方向为单位向量时，t 才表示距离。 */
template <typename T> struct ray_hit_t {
  T t{};
};

using ray_hit = ray_hit_t<float>;
using dray_hit = ray_hit_t<double>;

namespace detail {

template <typename T> [[nodiscard]] inline bool finite_vector(const vec3_t<T>& v) noexcept {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

template <typename T> [[nodiscard]] inline bool valid_ray(const ray_t<T>& ray) noexcept {
  return finite_vector(ray.origin) && finite_vector(ray.direction) && ray.direction != vec3_t<T>{0};
}

template <typename T>
[[nodiscard]] inline std::optional<ray_hit_t<T>> make_ray_hit(double t) noexcept {
  if (!(t >= 0 && t <= std::numeric_limits<T>::max()))
    return std::nullopt;
  const auto parameter = static_cast<T>(t);
  if (parameter == 0 && t > 0)
    return std::nullopt;
  return ray_hit_t<T>{parameter};
}

} // namespace detail

/** @brief 求射线与闭包围盒的首次交点。起点在盒内或边界上时 t 为零。 */
template <typename T, typename U>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline auto intersect(const ray_t<T>& ray, const aabb_t<U>& box) noexcept
    -> std::optional<ray_hit_t<common_scalar_t<T, U>>> {
  if (!detail::valid_ray(ray) || box.is_empty() || !detail::finite_vector(box.min) ||
      !detail::finite_vector(box.max))
    return std::nullopt;

  double enter = 0;
  double leave = std::numeric_limits<double>::infinity();
  for (glm::length_t i = 0; i < 3; ++i) {
    const double direction = ray.direction[i];
    const double origin = ray.origin[i];
    if (direction == 0) {
      if (origin < box.min[i] || origin > box.max[i])
        return std::nullopt;
      continue;
    }
    const auto parameter = [origin, direction](double bound) {
      const double delta = bound - origin;
      return std::isfinite(delta) ? delta / direction
                                  : (bound * 0.5 - origin * 0.5) / (direction * 0.5);
    };
    const double a = parameter(box.min[i]);
    const double b = parameter(box.max[i]);
    enter = std::max(enter, std::min(a, b));
    leave = std::min(leave, std::max(a, b));
    if (enter > leave)
      return std::nullopt;
  }
  return detail::make_ray_hit<common_scalar_t<T, U>>(enter);
}

/** @brief 双面射线求交，含边和顶点。退化三角形、平行或共面的射线返回空。 */
template <typename T, typename U>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline auto intersect(const ray_t<T>& ray, const triangle_t<U>& triangle) noexcept
    -> std::optional<ray_hit_t<common_scalar_t<T, U>>> {
  if (!detail::valid_ray(ray) || !detail::finite_vector(triangle.a) ||
      !detail::finite_vector(triangle.b) || !detail::finite_vector(triangle.c))
    return std::nullopt;

  // 以射线方向的最大分量为深度轴，将射线投影成原点。三条有向边同号表示命中。
  const dvec3 direction{ray.direction};
  const dvec3 magnitude = glm::abs(direction);
  glm::length_t z = magnitude.x >= magnitude.y ? 0 : 1;
  if (magnitude.z > magnitude[z])
    z = 2;
  const glm::length_t x = (z + 1) % 3;
  const glm::length_t y = (x + 1) % 3;
  const dvec3 a = dvec3{triangle.a} - dvec3{ray.origin};
  const dvec3 b = dvec3{triangle.b} - dvec3{ray.origin};
  const dvec3 c = dvec3{triangle.c} - dvec3{ray.origin};
  const double slope_x = direction[x] / direction[z];
  const double slope_y = direction[y] / direction[z];
  const auto project = [&](const dvec3& p) {
    return dvec2{p[x] - slope_x * p[z], p[y] - slope_y * p[z]};
  };
  dvec2 pa = project(a), pb = project(b), pc = project(c);
  // 极端尺度才按二的幂缩放，给后续边函数乘积保留指数空间。
  for (glm::length_t i = 0; i < 2; ++i) {
    const double extent = std::max({std::abs(pa[i]), std::abs(pb[i]), std::abs(pc[i])});
    if (!(extent > 0) || !std::isfinite(extent))
      return std::nullopt;
    if (extent >= 0x1p-450 && extent <= 0x1p450)
      continue;
    const int exponent = std::ilogb(extent);
    pa[i] = std::scalbn(pa[i], -exponent);
    pb[i] = std::scalbn(pb[i], -exponent);
    pc[i] = std::scalbn(pc[i], -exponent);
  }
  const auto edge = [](dvec2 p, dvec2 q) { return p.x * q.y - p.y * q.x; };
  const double wa = edge(pb, pc), wb = edge(pc, pa), wc = edge(pa, pb);
  if ((wa < 0 || wb < 0 || wc < 0) && (wa > 0 || wb > 0 || wc > 0))
    return std::nullopt;
  const double sum = wa + wb + wc;
  // 投影面积在边函数的舍入误差内时，无法区分平行、共面或退化情形。
  const auto products = [](dvec2 p, dvec2 q) {
    return std::abs(p.x * q.y) + std::abs(p.y * q.x);
  };
  const double error_bound = 8 * std::numeric_limits<double>::epsilon() *
                             (products(pb, pc) + products(pc, pa) + products(pa, pb));
  if (std::abs(sum) <= error_bound)
    return std::nullopt;
  const double depth = (wa / sum) * a[z] + (wb / sum) * b[z] + (wc / sum) * c[z];
  return detail::make_ray_hit<common_scalar_t<T, U>>(depth / direction[z]);
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(plane_t<T> value, sphere_t<U> bounds) noexcept {
  return abs(value.signed_distance(bounds.center)) <= bounds.radius;
}

template <typename T, typename U>
[[nodiscard]] constexpr bool intersects(frustum_t<T> bounds, sphere_t<U> value) noexcept {
  if (!(value.radius >= 0))
    return false;
  return bounds.left.signed_distance(value.center) >= -value.radius &&
         bounds.right.signed_distance(value.center) >= -value.radius &&
         bounds.bottom.signed_distance(value.center) >= -value.radius &&
         bounds.top.signed_distance(value.center) >= -value.radius &&
         bounds.near_plane.signed_distance(value.center) >= -value.radius &&
         bounds.far_plane.signed_distance(value.center) >= -value.radius;
}

} // namespace caors::math

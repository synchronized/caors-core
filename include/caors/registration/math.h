// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math.h"
#include "caors/registration.h"

#include <cstdint>
#include <string_view>

namespace caors::math {

inline constexpr std::string_view vec2_meta_name = "caors.math.vec2";
inline constexpr std::string_view vec3_meta_name = "caors.math.vec3";
inline constexpr std::string_view vec4_meta_name = "caors.math.vec4";
inline constexpr std::string_view quat_meta_name = "caors.math.quat";
inline constexpr std::string_view transform_meta_name = "caors.math.transform";
inline constexpr std::string_view mat2_meta_name = "caors.math.mat2";
inline constexpr std::string_view mat3_meta_name = "caors.math.mat3";
inline constexpr std::string_view mat4_meta_name = "caors.math.mat4";
inline constexpr std::string_view rect_meta_name = "caors.math.rect";
inline constexpr std::string_view aabb_meta_name = "caors.math.aabb";
inline constexpr std::string_view triangle_meta_name = "caors.math.triangle";
inline constexpr std::string_view ray_meta_name = "caors.math.ray";
inline constexpr std::string_view sphere_meta_name = "caors.math.sphere";
inline constexpr std::string_view plane_meta_name = "caors.math.plane";
inline constexpr std::string_view frustum_meta_name = "caors.math.frustum";

template <typename T> inline constexpr std::string_view vec2_meta_name_of = "";
template <typename T> inline constexpr std::string_view vec3_meta_name_of = "";
template <typename T> inline constexpr std::string_view vec4_meta_name_of = "";
template <typename T> inline constexpr std::string_view quat_meta_name_of = "";
template <typename T> inline constexpr std::string_view mat2_meta_name_of = "";
template <typename T> inline constexpr std::string_view mat3_meta_name_of = "";
template <typename T> inline constexpr std::string_view mat4_meta_name_of = "";
template <typename T> inline constexpr std::string_view rect_meta_name_of = "";
template <typename T> inline constexpr std::string_view aabb_meta_name_of = "";
template <typename T> inline constexpr std::string_view triangle_meta_name_of = "";
template <typename T> inline constexpr std::string_view ray_meta_name_of = "";
template <typename T> inline constexpr std::string_view sphere_meta_name_of = "";
template <typename T> inline constexpr std::string_view plane_meta_name_of = "";
template <typename T> inline constexpr std::string_view frustum_meta_name_of = "";

template <> inline constexpr std::string_view vec2_meta_name_of<float> = vec2_meta_name;
template <> inline constexpr std::string_view vec3_meta_name_of<float> = vec3_meta_name;
template <> inline constexpr std::string_view vec4_meta_name_of<float> = vec4_meta_name;
template <> inline constexpr std::string_view quat_meta_name_of<float> = quat_meta_name;
template <> inline constexpr std::string_view mat2_meta_name_of<float> = mat2_meta_name;
template <> inline constexpr std::string_view mat3_meta_name_of<float> = mat3_meta_name;
template <> inline constexpr std::string_view mat4_meta_name_of<float> = mat4_meta_name;
template <> inline constexpr std::string_view rect_meta_name_of<float> = rect_meta_name;
template <> inline constexpr std::string_view aabb_meta_name_of<float> = aabb_meta_name;
template <> inline constexpr std::string_view triangle_meta_name_of<float> = triangle_meta_name;
template <> inline constexpr std::string_view ray_meta_name_of<float> = ray_meta_name;
template <> inline constexpr std::string_view sphere_meta_name_of<float> = sphere_meta_name;
template <> inline constexpr std::string_view plane_meta_name_of<float> = plane_meta_name;
template <> inline constexpr std::string_view frustum_meta_name_of<float> = frustum_meta_name;

template <> inline constexpr std::string_view vec2_meta_name_of<double> = "caors.math.dvec2";
template <> inline constexpr std::string_view vec3_meta_name_of<double> = "caors.math.dvec3";
template <> inline constexpr std::string_view vec4_meta_name_of<double> = "caors.math.dvec4";
template <> inline constexpr std::string_view quat_meta_name_of<double> = "caors.math.dquat";
template <> inline constexpr std::string_view mat2_meta_name_of<double> = "caors.math.dmat2";
template <> inline constexpr std::string_view mat3_meta_name_of<double> = "caors.math.dmat3";
template <> inline constexpr std::string_view mat4_meta_name_of<double> = "caors.math.dmat4";
template <> inline constexpr std::string_view rect_meta_name_of<double> = "caors.math.drect";
template <> inline constexpr std::string_view aabb_meta_name_of<double> = "caors.math.daabb";
template <> inline constexpr std::string_view triangle_meta_name_of<double> = "caors.math.dtriangle";
template <> inline constexpr std::string_view ray_meta_name_of<double> = "caors.math.dray";
template <> inline constexpr std::string_view sphere_meta_name_of<double> = "caors.math.dsphere";
template <> inline constexpr std::string_view plane_meta_name_of<double> = "caors.math.dplane";
template <> inline constexpr std::string_view frustum_meta_name_of<double> = "caors.math.dfrustum";

template <> inline constexpr std::string_view vec2_meta_name_of<std::int32_t> = "caors.math.ivec2";
template <> inline constexpr std::string_view vec3_meta_name_of<std::int32_t> = "caors.math.ivec3";
template <> inline constexpr std::string_view vec4_meta_name_of<std::int32_t> = "caors.math.ivec4";
template <> inline constexpr std::string_view rect_meta_name_of<std::int32_t> = "caors.math.irect";
template <> inline constexpr std::string_view aabb_meta_name_of<std::int32_t> = "caors.math.iaabb";

template <> inline constexpr std::string_view vec2_meta_name_of<std::uint32_t> = "caors.math.uvec2";
template <> inline constexpr std::string_view vec3_meta_name_of<std::uint32_t> = "caors.math.uvec3";
template <> inline constexpr std::string_view vec4_meta_name_of<std::uint32_t> = "caors.math.uvec4";

/** @brief 注册 `math::vec2` 的 meta 类型和分量属性。 */
template <typename T = float>
[[nodiscard]] inline error register_vec2(meta::registry& registry,
                                         std::string_view name = vec2_meta_name_of<T>) {
  if (meta::find<vec2_t<T>>(registry)) {
    return {};
  }

  return registration::type_<vec2_t<T>>(registry, name)
      .property("x", &vec2_t<T>::x)
      .property("y", &vec2_t<T>::y)
      .commit();
}

/** @brief 注册 `math::vec3` 的 meta 类型和分量属性。 */
template <typename T = float>
[[nodiscard]] inline error register_vec3(meta::registry& registry,
                                         std::string_view name = vec3_meta_name_of<T>) {
  if (meta::find<vec3_t<T>>(registry)) {
    return {};
  }

  return registration::type_<vec3_t<T>>(registry, name)
      .property("x", &vec3_t<T>::x)
      .property("y", &vec3_t<T>::y)
      .property("z", &vec3_t<T>::z)
      .commit();
}

/** @brief 注册 `math::vec4` 的 meta 类型和分量属性。 */
template <typename T = float>
[[nodiscard]] inline error register_vec4(meta::registry& registry,
                                         std::string_view name = vec4_meta_name_of<T>) {
  if (meta::find<vec4_t<T>>(registry)) {
    return {};
  }

  return registration::type_<vec4_t<T>>(registry, name)
      .property("x", &vec4_t<T>::x)
      .property("y", &vec4_t<T>::y)
      .property("z", &vec4_t<T>::z)
      .property("w", &vec4_t<T>::w)
      .commit();
}

/** @brief 注册 `math::quat` 的 meta 类型和 `(x, y, z, w)` 分量属性。 */
template <typename T = float>
[[nodiscard]] inline error register_quat(meta::registry& registry,
                                         std::string_view name = quat_meta_name_of<T>) {
  if (meta::find<quat_t<T>>(registry)) {
    return {};
  }

  return registration::type_<quat_t<T>>(registry, name)
      .property("x", &quat_t<T>::x)
      .property("y", &quat_t<T>::y)
      .property("z", &quat_t<T>::z)
      .property("w", &quat_t<T>::w)
      .commit();
}

/** @brief 注册局部变换及其平移、旋转和缩放属性。 */
[[nodiscard]] inline error register_transform(meta::registry& registry,
                                              std::string_view name = transform_meta_name) {
  if (meta::find<transform>(registry)) {
    return {};
  }
  return registration::type_<transform>(registry, name)
      .property("translation", &transform::translation)
      .property("rotation", &transform::rotation)
      .property("scale", &transform::scale)
      .commit();
}

/** @brief 注册二阶方阵的反射身份。序列化模块通过具名记录读写各列。 */
template <typename T = float>
[[nodiscard]] inline error register_mat2(meta::registry& registry,
                                         std::string_view name = mat2_meta_name_of<T>) {
  if (meta::find<mat2_t<T>>(registry)) {
    return {};
  }

  return registration::type_<mat2_t<T>>(registry, name).commit();
}

/** @brief 注册三阶方阵的反射身份。序列化模块通过具名记录读写各列。 */
template <typename T = float>
[[nodiscard]] inline error register_mat3(meta::registry& registry,
                                         std::string_view name = mat3_meta_name_of<T>) {
  if (meta::find<mat3_t<T>>(registry)) {
    return {};
  }

  return registration::type_<mat3_t<T>>(registry, name).commit();
}

/** @brief 注册四阶方阵的反射身份。序列化模块通过具名记录读写各列。 */
template <typename T = float>
[[nodiscard]] inline error register_mat4(meta::registry& registry,
                                         std::string_view name = mat4_meta_name_of<T>) {
  if (meta::find<mat4_t<T>>(registry)) {
    return {};
  }

  return registration::type_<mat4_t<T>>(registry, name).commit();
}

/** @brief 注册 `math::rect` 的 meta 类型和 `position` / `size` 属性。 */
template <typename T = float>
[[nodiscard]] inline error register_rect(meta::registry& registry,
                                         std::string_view name = rect_meta_name_of<T>) {
  if (meta::find<rect_t<T>>(registry)) {
    return {};
  }

  return registration::type_<rect_t<T>>(registry, name)
      .property("position", &rect_t<T>::position)
      .property("size", &rect_t<T>::size)
      .commit();
}

/** @brief 注册 `math::aabb` 的 meta 类型和 `min` / `max` 属性。 */
template <typename T = float>
[[nodiscard]] inline error register_aabb(meta::registry& registry,
                                         std::string_view name = aabb_meta_name_of<T>) {
  if (meta::find<aabb_t<T>>(registry)) {
    return {};
  }

  return registration::type_<aabb_t<T>>(registry, name)
      .property("min", &aabb_t<T>::min)
      .property("max", &aabb_t<T>::max)
      .commit();
}

/** @brief 注册 `math::triangle` 及其三个顶点属性。 */
template <typename T = float>
[[nodiscard]] inline error register_triangle(meta::registry& registry,
                                        std::string_view name = triangle_meta_name_of<T>) {
  if (meta::find<triangle_t<T>>(registry)) {
    return {};
  }

  return registration::type_<triangle_t<T>>(registry, name)
      .property("a", &triangle_t<T>::a)
      .property("b", &triangle_t<T>::b)
      .property("c", &triangle_t<T>::c)
      .commit();
}

/** @brief 注册 `math::ray` 的 meta 类型和 `origin` / `direction` 属性。 */
template <typename T = float>
[[nodiscard]] inline error register_ray(meta::registry& registry,
                                        std::string_view name = ray_meta_name_of<T>) {
  if (meta::find<ray_t<T>>(registry)) {
    return {};
  }

  return registration::type_<ray_t<T>>(registry, name)
      .property("origin", &ray_t<T>::origin)
      .property("direction", &ray_t<T>::direction)
      .commit();
}

/** @brief 注册 `math::sphere` 的 meta 类型和 `center` / `radius` 属性。 */
template <typename T = float>
[[nodiscard]] inline error register_sphere(meta::registry& registry,
                                           std::string_view name = sphere_meta_name_of<T>) {
  if (meta::find<sphere_t<T>>(registry)) {
    return {};
  }

  return registration::type_<sphere_t<T>>(registry, name)
      .property("center", &sphere_t<T>::center)
      .property("radius", &sphere_t<T>::radius)
      .commit();
}

/** @brief 注册 `math::plane` 的 meta 类型和 `normal` / `distance` 属性。 */
template <typename T = float>
[[nodiscard]] inline error register_plane(meta::registry& registry,
                                          std::string_view name = plane_meta_name_of<T>) {
  if (meta::find<plane_t<T>>(registry)) {
    return {};
  }

  return registration::type_<plane_t<T>>(registry, name)
      .property("normal", &plane_t<T>::normal)
      .property("distance", &plane_t<T>::distance)
      .commit();
}

/** @brief 注册 `math::frustum` 的 meta 类型和六个裁剪平面属性。 */
template <typename T = float>
[[nodiscard]] inline error register_frustum(meta::registry& registry,
                                            std::string_view name = frustum_meta_name_of<T>) {
  if (meta::find<frustum_t<T>>(registry)) {
    return {};
  }

  return registration::type_<frustum_t<T>>(registry, name)
      .property("left", &frustum_t<T>::left)
      .property("right", &frustum_t<T>::right)
      .property("bottom", &frustum_t<T>::bottom)
      .property("top", &frustum_t<T>::top)
      .property("near", &frustum_t<T>::near_plane)
      .property("far", &frustum_t<T>::far_plane)
      .commit();
}

/** @brief 注册当前内建数学值类型的 meta 类型。 */
[[nodiscard]] inline error register_meta_types(meta::registry& registry) {
  if (const error status = register_vec2(registry); status) {
    return status;
  }
  if (const error status = register_vec3(registry); status) {
    return status;
  }
  if (const error status = register_vec4(registry); status) {
    return status;
  }
  if (const error status = register_quat(registry); status) {
    return status;
  }
  if (const error status = register_transform(registry); status) {
    return status;
  }
  if (const error status = register_mat2(registry); status) {
    return status;
  }
  if (const error status = register_mat3(registry); status) {
    return status;
  }
  if (const error status = register_mat4(registry); status) {
    return status;
  }
  if (const error status = register_rect(registry); status) {
    return status;
  }
  if (const error status = register_aabb(registry); status) {
    return status;
  }
  if (const error status = register_triangle(registry); status) {
    return status;
  }
  if (const error status = register_ray(registry); status) {
    return status;
  }
  if (const error status = register_sphere(registry); status) {
    return status;
  }
  if (const error status = register_plane(registry); status) {
    return status;
  }
  return register_frustum(registry);
}

} // namespace caors::math

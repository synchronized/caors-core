// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/integration/math_identity.h"
#include "caors/meta/registry_builder.h"

#include <array>

namespace caors::integration::detail {

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::vec2_t<S>>& type) {
  using native = math::vec2_t<S>;
  type.template property<&native::x>("x");
  type.template property<&native::y>("y");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::vec3_t<S>>& type) {
  using native = math::vec3_t<S>;
  type.template property<&native::x>("x");
  type.template property<&native::y>("y");
  type.template property<&native::z>("z");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::vec4_t<S>>& type) {
  using native = math::vec4_t<S>;
  type.template property<&native::x>("x");
  type.template property<&native::y>("y");
  type.template property<&native::z>("z");
  type.template property<&native::w>("w");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::quat_t<S>>& type) {
  using native = math::quat_t<S>;
  type.template property<&native::x>("x");
  type.template property<&native::y>("y");
  type.template property<&native::z>("z");
  type.template property<&native::w>("w");
}

inline void add_fields(meta::registry_builder::type_registration<transform>& type) {
  type.property<&transform::translation>("translation");
  type.property<&transform::rotation>("rotation");
  type.property<&transform::scale>("scale");
}

template <glm::length_t N, typename S> using matrix_columns = std::array<glm::vec<N, S>, N>;

template <glm::length_t N, typename S>
matrix_columns<N, S> read_columns(const glm::mat<N, N, S>& matrix) noexcept {
  matrix_columns<N, S> columns;
  for (glm::length_t i = 0; i < N; ++i)
    columns[i] = matrix[i];
  return columns;
}

template <glm::length_t N, typename S>
void write_columns(glm::mat<N, N, S>& matrix, const matrix_columns<N, S>& columns) noexcept {
  for (glm::length_t i = 0; i < N; ++i)
    matrix[i] = columns[i];
}

template <glm::length_t N, typename S>
void add_fields(meta::registry_builder::type_registration<glm::mat<N, N, S>>& type) {
  type.template property<&read_columns<N, S>, &write_columns<N, S>>("columns");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::rect_t<S>>& type) {
  using native = math::rect_t<S>;
  type.template property<&native::position>("position");
  type.template property<&native::size>("size");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::aabb_t<S>>& type) {
  using native = math::aabb_t<S>;
  type.template property<&native::min>("min");
  type.template property<&native::max>("max");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::triangle_t<S>>& type) {
  using native = math::triangle_t<S>;
  type.template property<&native::a>("a");
  type.template property<&native::b>("b");
  type.template property<&native::c>("c");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::ray_t<S>>& type) {
  using native = math::ray_t<S>;
  type.template property<&native::origin>("origin");
  type.template property<&native::direction>("direction");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::sphere_t<S>>& type) {
  using native = math::sphere_t<S>;
  type.template property<&native::center>("center");
  type.template property<&native::radius>("radius");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::plane_t<S>>& type) {
  using native = math::plane_t<S>;
  type.template property<&native::normal>("normal");
  type.template property<&native::distance>("distance");
}

template <typename S>
void add_fields(meta::registry_builder::type_registration<math::frustum_t<S>>& type) {
  using native = math::frustum_t<S>;
  type.template property<&native::left>("left");
  type.template property<&native::right>("right");
  type.template property<&native::bottom>("bottom");
  type.template property<&native::top>("top");
  type.template property<&native::near_plane>("near");
  type.template property<&native::far_plane>("far");
}

template <typename T, typename Annotate>
CAORS_LOCAL error add_math_type(meta::registry_builder& builder, Annotate annotate) {
  auto type = builder.type<T>(caors::declared_stable_type_id<T>().value(),
                              caors::declared_type_name<T>());
  add_fields(type);
  annotate(type);
  return type.commit();
}

template <typename... Ts, typename Annotate>
CAORS_LOCAL error add_math_types(meta::registry_builder& builder, Annotate annotate) {
  error status;
  (void)((status = add_math_type<Ts>(builder, annotate)).failed() || ...);
  return status;
}

template <typename Annotate>
CAORS_LOCAL error add_float_math_types(meta::registry_builder& builder, Annotate annotate) {
  using namespace math;
  return add_math_types<vec2, vec3, vec4, quat, transform, mat2, mat3, mat4, rect, aabb, triangle,
                        ray, sphere, plane, frustum>(builder, annotate);
}

} // namespace caors::integration::detail

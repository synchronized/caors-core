// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/matrix.h"
#include "caors/math/quaternion.h"

#include <cmath>
#include <limits>
#include <optional>

namespace caors {

/** @brief 局部平移、旋转和缩放。默认构造得到单位变换。 */
struct transform {
  vec3 translation{0.0F};                ///< 父坐标系中的平移量。
  quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; ///< 局部旋转，使用单位四元数。
  vec3 scale{1.0F};                      ///< 沿局部坐标轴的缩放因子。
};

static_assert(sizeof(transform) == 40);

} // namespace caors

namespace caors::math {

/** @brief 创建平移矩阵。矩阵按列向量语义使用，即 `matrix * vector`。 */
template <typename T> [[nodiscard]] constexpr mat4_t<T> translation(vec3_t<T> offset) noexcept {
  mat4_t<T> result{1};
  result[3][0] = offset.x;
  result[3][1] = offset.y;
  result[3][2] = offset.z;
  return result;
}

/** @brief 创建缩放矩阵。 */
template <typename T> [[nodiscard]] constexpr mat4_t<T> scaling(vec3_t<T> scale) noexcept {
  mat4_t<T> result{1};
  result[0][0] = scale.x;
  result[1][1] = scale.y;
  result[2][2] = scale.z;
  return result;
}

/** @brief 创建绕 X 轴旋转的矩阵，角度单位为弧度。 */
template <typename T> [[nodiscard]] inline mat4_t<T> rotation_x(T radians) noexcept {
  const T cosine = static_cast<T>(std::cos(radians));
  const T sine = static_cast<T>(std::sin(radians));
  mat4_t<T> result{1};
  result[1][1] = cosine;
  result[2][1] = -sine;
  result[1][2] = sine;
  result[2][2] = cosine;
  return result;
}

/** @brief 创建绕 Y 轴旋转的矩阵，角度单位为弧度。 */
template <typename T> [[nodiscard]] inline mat4_t<T> rotation_y(T radians) noexcept {
  const T cosine = static_cast<T>(std::cos(radians));
  const T sine = static_cast<T>(std::sin(radians));
  mat4_t<T> result{1};
  result[0][0] = cosine;
  result[2][0] = sine;
  result[0][2] = -sine;
  result[2][2] = cosine;
  return result;
}

/** @brief 创建绕 Z 轴旋转的矩阵，角度单位为弧度。 */
template <typename T> [[nodiscard]] inline mat4_t<T> rotation_z(T radians) noexcept {
  const T cosine = static_cast<T>(std::cos(radians));
  const T sine = static_cast<T>(std::sin(radians));
  mat4_t<T> result{1};
  result[0][0] = cosine;
  result[1][0] = -sine;
  result[0][1] = sine;
  result[1][1] = cosine;
  return result;
}

/** @brief 将四元数转换为旋转矩阵。 */
template <typename T> [[nodiscard]] inline mat4_t<T> rotation(quat_t<T> value) noexcept {
  return glm::mat4_cast(normalized(value));
}

/** @brief 创建平移、旋转、缩放组合矩阵。 */
template <typename T>
[[nodiscard]] inline mat4_t<T> trs(vec3_t<T> position, quat_t<T> orientation,
                                   vec3_t<T> scale) noexcept {
  return translation(position) * rotation(orientation) * scaling(scale);
}

/** @brief 生成作用于列向量的局部矩阵，依次应用缩放、旋转、平移。 */
[[nodiscard]] inline mat4 to_matrix(const transform& local) noexcept {
  return trs(local.translation, local.rotation, local.scale);
}

namespace detail {

[[nodiscard]] inline bool is_finite_affine(const mat4& matrix) noexcept {
  for (glm::length_t column = 0; column < 4; ++column) {
    for (glm::length_t row = 0; row < 4; ++row) {
      if (!std::isfinite(matrix[column][row]))
        return false;
    }
  }
  return matrix[0].w == 0 && matrix[1].w == 0 && matrix[2].w == 0 && matrix[3].w == 1;
}

[[nodiscard]] inline std::optional<dmat3> inverse_affine_linear(const mat4& matrix) noexcept {
  if (!is_finite_affine(matrix))
    return std::nullopt;

  // 用三列长度的乘积衡量相对体积，避免把小尺度的正交基误判为奇异。
  const dmat3 linear{mat3{matrix}};
  const double volume_scale =
      glm::length(linear[0]) * glm::length(linear[1]) * glm::length(linear[2]);
  if (std::abs(glm::determinant(linear)) <= std::numeric_limits<float>::epsilon() * volume_scale)
    return std::nullopt;
  return glm::inverse(linear);
}

} // namespace detail

/** @brief 将有限仿射矩阵分解为局部 TRS，反射的负号固定归入 X 轴。
 * @param tolerance 非负有限容差，用于单位轴间点积及各列相对重组误差。
 * @return 零缩放、退化、剪切超限或结果无法用单精度 TRS 表示时返回空。
 */
[[nodiscard]] inline std::optional<transform> try_decompose_trs(const mat4& matrix,
                                                               float tolerance = 1e-5F) noexcept {
  if (!std::isfinite(tolerance) || tolerance < 0 || !detail::is_finite_affine(matrix))
    return std::nullopt;

  dmat3 axes{mat3{matrix}};
  dvec3 lengths;
  for (glm::length_t i = 0; i < 3; ++i) {
    lengths[i] = glm::length(axes[i]);
    if (lengths[i] == 0 || lengths[i] > std::numeric_limits<float>::max())
      return std::nullopt;
    axes[i] /= lengths[i];
  }
  const double orientation = glm::determinant(axes);
  if (std::abs(orientation) <= std::numeric_limits<float>::epsilon() ||
      std::abs(glm::dot(axes[0], axes[1])) > tolerance ||
      std::abs(glm::dot(axes[1], axes[2])) > tolerance ||
      std::abs(glm::dot(axes[2], axes[0])) > tolerance)
    return std::nullopt;

  vec3 scale{lengths};
  if (orientation < 0) {
    axes[0] = -axes[0];
    scale.x = -scale.x;
  }
  const transform local{vec3{matrix[3]}, normalized(quat{glm::quat_cast(axes)}), scale};
  // 按实际返回的单精度值重组，分别衡量各列，避免大轴或平移掩盖小轴误差。
  const mat4 rebuilt = to_matrix(local);
  for (glm::length_t i = 0; i < 3; ++i) {
    const double error = glm::length(dvec3{rebuilt[i]} - dvec3{matrix[i]});
    if (!(error <= tolerance * lengths[i]))
      return std::nullopt;
  }
  return local;
}

/** @brief 求仿射矩阵的逆。含非有限值、非仿射、基轴线性相关或接近相关、结果溢出时返回空。 */
[[nodiscard]] inline std::optional<mat4> try_inverse_affine(const mat4& matrix) noexcept {
  const auto linear_inverse = detail::inverse_affine_linear(matrix);
  if (!linear_inverse)
    return std::nullopt;

  dmat4 inverse{*linear_inverse};
  inverse[3] = dvec4{-(*linear_inverse * dvec3{matrix[3]}), 1.0};
  const dvec4 max_component{std::numeric_limits<float>::max()};
  for (glm::length_t column = 0; column < 4; ++column) {
    if (glm::any(glm::greaterThan(glm::abs(inverse[column]), max_component)))
      return std::nullopt;
  }
  return mat4{inverse};
}

/** @brief 用仿射线性部分的逆转置变换法线并归一化。无效矩阵、零法线或非有限法线返回空。 */
[[nodiscard]] inline std::optional<vec3> try_transform_normal(const mat4& matrix,
                                                              const vec3& normal) noexcept {
  const auto linear_inverse = detail::inverse_affine_linear(matrix);
  if (!linear_inverse)
    return std::nullopt;

  const dvec3 transformed = glm::transpose(*linear_inverse) * dvec3{normal};
  const double length = glm::length(transformed);
  if (!std::isfinite(length) || length == 0.0)
    return std::nullopt;
  return vec3{transformed / length};
}

/** @brief 按点语义变换三维坐标，使用 `w = 1`，不做透视除法。 */
template <typename T>
[[nodiscard]] constexpr vec3_t<T> transform_point(const mat4_t<T>& matrix,
                                                  vec3_t<T> point) noexcept {
  const vec4_t<T> transformed = matrix * vec4_t<T>{point.x, point.y, point.z, T{1}};
  return {transformed.x, transformed.y, transformed.z};
}

/** @brief 按向量语义变换三维值，使用 `w = 0`。 */
template <typename T>
[[nodiscard]] constexpr vec3_t<T> transform_vector(const mat4_t<T>& matrix,
                                                   vec3_t<T> vector) noexcept {
  const vec4_t<T> transformed = matrix * vec4_t<T>{vector.x, vector.y, vector.z, T{}};
  return {transformed.x, transformed.y, transformed.z};
}

/** @brief 按方向语义变换三维值，并归一化结果。 */
template <typename T>
[[nodiscard]] inline vec3_t<T> transform_direction(const mat4_t<T>& matrix,
                                                   vec3_t<T> direction) noexcept {
  return normalized(transform_vector(matrix, direction));
}

} // namespace caors::math

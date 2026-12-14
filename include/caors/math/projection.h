// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/math/constants.h"
#include "caors/math/geometry.h"
#include "caors/math/matrix.h"
#include "caors/math/rect.h"

#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>

namespace caors::math {

/** @brief 视图/投影矩阵的手系约定。 */
enum class handedness {
  right,
  left,
};

/** @brief 裁剪空间深度范围约定。 */
enum class clip_depth {
  zero_to_one,
  negative_one_to_one,
};

namespace detail {

template <typename T>
[[nodiscard]] constexpr vec4_t<T> matrix_row(const mat4_t<T>& matrix, glm::length_t row) noexcept {
  return {matrix[0][row], matrix[1][row], matrix[2][row], matrix[3][row]};
}

template <typename T> [[nodiscard]] inline plane_t<T> plane_from_coefficients(vec4_t<T> value) {
  return normalized(plane_t<T>{{value.x, value.y, value.z}, value.w});
}

} // namespace detail

/** @brief 创建 look-at 视图矩阵。 */
template <handedness Handedness = handedness::right, typename T>
[[nodiscard]] inline mat4_t<T> look_at(vec3_t<T> eye, vec3_t<T> target, vec3_t<T> up) noexcept {
  const vec3_t<T> forward = normalized(target - eye);
  mat4_t<T> result{1};

  if constexpr (Handedness == handedness::right) {
    const vec3_t<T> side = normalized(math::cross(forward, up));
    const vec3_t<T> camera_up = math::cross(side, forward);

    result[0][0] = side.x;
    result[1][0] = side.y;
    result[2][0] = side.z;
    result[3][0] = -math::dot(side, eye);
    result[0][1] = camera_up.x;
    result[1][1] = camera_up.y;
    result[2][1] = camera_up.z;
    result[3][1] = -math::dot(camera_up, eye);
    result[0][2] = -forward.x;
    result[1][2] = -forward.y;
    result[2][2] = -forward.z;
    result[3][2] = math::dot(forward, eye);
  } else {
    const vec3_t<T> side = normalized(math::cross(up, forward));
    const vec3_t<T> camera_up = math::cross(forward, side);

    result[0][0] = side.x;
    result[1][0] = side.y;
    result[2][0] = side.z;
    result[3][0] = -math::dot(side, eye);
    result[0][1] = camera_up.x;
    result[1][1] = camera_up.y;
    result[2][1] = camera_up.z;
    result[3][1] = -math::dot(camera_up, eye);
    result[0][2] = forward.x;
    result[1][2] = forward.y;
    result[2][2] = forward.z;
    result[3][2] = -math::dot(forward, eye);
  }

  return result;
}

/** @brief 创建透视投影矩阵。常规相机要求视场角在 (0, π) 弧度内、宽高比和近面为正、
 * 远面大于近面。正无穷的远面表示无限远；外部输入可用 try_perspective 校验。
 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
[[nodiscard]] inline mat4_t<T> perspective(T fov_y, T aspect, T near_z, T far_z) noexcept {
  const T focal_length = T{1} / static_cast<T>(std::tan(fov_y * T{0.5}));
  mat4_t<T> result{0};
  result[0][0] = focal_length / aspect;
  result[1][1] = focal_length;

  constexpr T forward_sign = Handedness == handedness::right ? -T{1} : T{1};
  result[2][3] = forward_sign;
  if (std::isinf(far_z) && far_z > T{}) {
    // 直接取 far_z 趋于正无穷时的系数，避免无穷除以无穷。
    result[2][2] = forward_sign;
    result[3][2] = Depth == clip_depth::zero_to_one ? -near_z : -T{2} * near_z;
    return result;
  }

  // 先除以跨度再乘距离，避免近远距离的乘积先溢出或下溢。
  const T span = far_z - near_z;
  const T far_ratio = far_z / span;
  const T near_ratio = near_z / span;
  constexpr T depth_scale = Depth == clip_depth::zero_to_one ? T{1} : T{2};
  result[3][2] = std::abs(near_z) <= std::abs(far_z) ? -near_z * (depth_scale * far_ratio)
                                                     : -far_z * (depth_scale * near_ratio);
  if constexpr (Depth == clip_depth::zero_to_one) {
    result[2][2] = forward_sign * far_ratio;
  } else {
    result[2][2] = forward_sign * (far_ratio + near_ratio);
  }
  return result;
}

namespace detail {
template <typename T>
[[nodiscard]] inline bool valid_perspective(T fov_y, T aspect, T near_z, T far_z) noexcept {
  return fov_y > T{} && fov_y < pi_v<T> && fov_y * T{0.5} != T{} && std::isfinite(aspect) &&
         aspect > T{} && std::isfinite(near_z) && near_z > T{} && far_z > near_z;
}
} // namespace detail

/** @brief 校验相机参数并创建透视投影。垂直视场角以弧度计，须在 (0, π) 内。
 * 宽高比与近面距离须为有限正数。远面须大于近面，可取正无穷表示无限远。
 * 输入无效或投影系数超出浮点范围、下溢为零时返回空。
 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<mat4_t<T>> try_perspective(T fov_y, T aspect, T near_z,
                                                              T far_z) noexcept {
  if (!detail::valid_perspective(fov_y, aspect, near_z, far_z))
    return std::nullopt;

  const auto result = perspective<Handedness, Depth>(fov_y, aspect, near_z, far_z);
  if (!std::isfinite(result[0][0]) || result[0][0] == T{} || !std::isfinite(result[1][1]) ||
      result[1][1] == T{} || !std::isfinite(result[2][2]) || !std::isfinite(result[3][2]) ||
      result[3][2] == T{})
    return std::nullopt;
  return result;
}

/** @brief 构造零到一深度的反向透视投影，近面映射到 1，远面映射到 0。
 * 垂直视场角以弧度计，参数约束同 try_perspective。允许正无穷远面。
 * 参数无效或有限远面系数溢出、下溢为零时返回空。深度比较与清屏由调用方配置。
 */
template <handedness Handedness = handedness::right, typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<mat4_t<T>>
try_reverse_z_perspective(T fov_y, T aspect, T near_z, T far_z) noexcept {
  if (!detail::valid_perspective(fov_y, aspect, near_z, far_z))
    return std::nullopt;

  // 直接计算反向系数，避免通过 1 减去接近 1 的常规系数而丢失远面精度。
  const T focal = T{1} / std::tan(fov_y * T{0.5});
  constexpr T sign = Handedness == handedness::right ? -T{1} : T{1};
  mat4_t<T> result{0};
  result[0][0] = focal / aspect;
  result[1][1] = focal;
  result[2][3] = sign;
  result[3][2] = near_z;
  if (!std::isinf(far_z)) {
    const T span = far_z - near_z;
    result[2][2] = -sign * (near_z / span);
    result[3][2] = near_z * (far_z / span);
    if (result[2][2] == T{} || !std::isfinite(result[3][2]))
      return std::nullopt;
  }
  if (!std::isfinite(result[0][0]) || result[0][0] == T{} || !std::isfinite(focal) || focal == T{})
    return std::nullopt;
  return result;
}

/** @brief 创建正交投影矩阵。三对边界须有限且各自不重合，系数及中间和差应可表示。 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
[[nodiscard]] constexpr mat4_t<T> orthographic(T left, T right, T bottom, T top, T near_z,
                                               T far_z) noexcept {
  mat4_t<T> result{1};
  result[0][0] = T{2} / (right - left);
  result[3][0] = -(right + left) / (right - left);
  result[1][1] = T{2} / (top - bottom);
  result[3][1] = -(top + bottom) / (top - bottom);

  if constexpr (Handedness == handedness::right) {
    if constexpr (Depth == clip_depth::zero_to_one) {
      result[2][2] = T{1} / (near_z - far_z);
      result[3][2] = near_z / (near_z - far_z);
    } else {
      result[2][2] = T{2} / (near_z - far_z);
      result[3][2] = (far_z + near_z) / (near_z - far_z);
    }
  } else {
    if constexpr (Depth == clip_depth::zero_to_one) {
      result[2][2] = T{1} / (far_z - near_z);
      result[3][2] = -near_z / (far_z - near_z);
    } else {
      result[2][2] = T{2} / (far_z - near_z);
      result[3][2] = -(far_z + near_z) / (far_z - near_z);
    }
  }

  return result;
}

/** @brief 从三对有向边界创建正交投影，允许翻转任一轴。
 * 边界重合、非有限或矩阵系数无法表示时返回空。
 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] inline std::optional<mat4_t<T>> try_orthographic(T left, T right, T bottom, T top,
                                                               T near_z, T far_z) noexcept {
  if (!std::isfinite(left) || !std::isfinite(right) || !std::isfinite(bottom) ||
      !std::isfinite(top) || !std::isfinite(near_z) || !std::isfinite(far_z) ||
      left == right || bottom == top || near_z == far_z)
    return std::nullopt;

  // 对极大边界先减半，避免求和或跨度溢出。平移项是比值，只需还原各轴的缩放系数。
  const auto axis_factor = [](T a, T b) {
    constexpr T half_max = std::numeric_limits<T>::max() / T{2};
    return std::abs(a) > half_max || std::abs(b) > half_max ? T{0.5} : T{1};
  };
  const vec3_t<T> factor{axis_factor(left, right), axis_factor(bottom, top),
                         axis_factor(near_z, far_z)};
  auto result = orthographic<Handedness, Depth>(left * factor.x, right * factor.x,
                                               bottom * factor.y, top * factor.y,
                                               near_z * factor.z, far_z * factor.z);
  for (glm::length_t axis = 0; axis < 3; ++axis) {
    result[axis][axis] *= factor[axis];
    if (!std::isfinite(result[axis][axis]) || result[axis][axis] == T{} ||
        !std::isfinite(result[3][axis]))
      return std::nullopt;
  }
  return result;
}

/** @brief 按列向量语义组合 view-projection 矩阵。 */
template <typename T>
[[nodiscard]] constexpr mat4_t<T> view_projection(const mat4_t<T>& projection,
                                                  const mat4_t<T>& view) noexcept {
  return projection * view;
}

/** @brief 创建透视 view-projection 矩阵。 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
[[nodiscard]] inline mat4_t<T> perspective_view_projection(vec3_t<T> eye, vec3_t<T> target,
                                                           vec3_t<T> up, T fov_y, T aspect,
                                                           T near_z, T far_z) noexcept {
  return view_projection(perspective<Handedness, Depth>(fov_y, aspect, near_z, far_z),
                         look_at<Handedness>(eye, target, up));
}

/** @brief 创建正交 view-projection 矩阵。 */
template <handedness Handedness = handedness::right, clip_depth Depth = clip_depth::zero_to_one,
          typename T>
[[nodiscard]] inline mat4_t<T> orthographic_view_projection(vec3_t<T> eye, vec3_t<T> target,
                                                            vec3_t<T> up, T left, T right, T bottom,
                                                            T top, T near_z, T far_z) noexcept {
  return view_projection(orthographic<Handedness, Depth>(left, right, bottom, top, near_z, far_z),
                         look_at<Handedness>(eye, target, up));
}

/** @brief 从 view-projection 矩阵提取视锥体平面。无限远投影的远面法线为零，其半空间包含所有点。 */
template <clip_depth Depth = clip_depth::zero_to_one, typename T>
[[nodiscard]] inline frustum_t<T> extract_frustum(const mat4_t<T>& view_projection_matrix) {
  const vec4_t<T> row0 = detail::matrix_row(view_projection_matrix, 0);
  const vec4_t<T> row1 = detail::matrix_row(view_projection_matrix, 1);
  const vec4_t<T> row2 = detail::matrix_row(view_projection_matrix, 2);
  const vec4_t<T> row3 = detail::matrix_row(view_projection_matrix, 3);

  frustum_t<T> result{};
  result.left = detail::plane_from_coefficients(row3 + row0);
  result.right = detail::plane_from_coefficients(row3 - row0);
  result.bottom = detail::plane_from_coefficients(row3 + row1);
  result.top = detail::plane_from_coefficients(row3 - row1);
  if constexpr (Depth == clip_depth::zero_to_one) {
    result.near_plane = detail::plane_from_coefficients(row2);
  } else {
    result.near_plane = detail::plane_from_coefficients(row3 + row2);
  }
  result.far_plane = detail::plane_from_coefficients(row3 - row2);
  return result;
}

/** @brief 从零到一的反向深度矩阵提取视锥，按几何距离命名近远面。 */
template <typename T>
[[nodiscard]] inline frustum_t<T> extract_reverse_z_frustum(const mat4_t<T>& matrix) {
  auto result = extract_frustum<clip_depth::zero_to_one>(matrix);
  const auto near_plane = result.far_plane;
  result.far_plane = result.near_plane;
  result.near_plane = near_plane;
  return result;
}

namespace detail {
template <typename T>
[[nodiscard]] constexpr bool valid_viewport(rect_t<T> viewport, T depth_span, T epsilon) noexcept {
  return finite_scalar(epsilon) && epsilon >= 0 && finite_scalar(depth_span) &&
         finite_scalar(viewport.position.x) && finite_scalar(viewport.position.y) &&
         finite_scalar(viewport.size.x) && finite_scalar(viewport.size.y) &&
         abs(viewport.size.x) > epsilon && abs(viewport.size.y) > epsilon &&
         abs(depth_span) > epsilon;
}

template <clip_depth Depth, typename T>
[[nodiscard]] constexpr vec3_t<T> clip_to_viewport(vec4_t<T> clip, rect_t<T> viewport, T min_depth,
                                                   T max_depth) noexcept {
  const vec3_t<T> ndc{clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
  const T normalized_depth = Depth == clip_depth::zero_to_one ? ndc.z : (ndc.z + T{1}) * T{0.5};

  return {
      viewport.position.x + (ndc.x + T{1}) * viewport.size.x * T{0.5},
      viewport.position.y + (ndc.y + T{1}) * viewport.size.y * T{0.5},
      min_depth + (max_depth - min_depth) * normalized_depth,
  };
}
} // namespace detail

/** @brief 把世界坐标投影到 viewport。调用方须保证齐次 w 非零，Y 轴方向由视口约定。 */
template <clip_depth Depth = clip_depth::zero_to_one, typename T>
[[nodiscard]] constexpr vec3_t<T> project_point(const mat4_t<T>& view_projection_matrix,
                                                rect_t<T> viewport, vec3_t<T> point,
                                                T min_depth = T{}, T max_depth = T{1}) noexcept {
  const vec4_t<T> clip = view_projection_matrix * vec4_t<T>{point.x, point.y, point.z, T{1}};
  return detail::clip_to_viewport<Depth>(clip, viewport, min_depth, max_depth);
}

/** @brief 受检世界坐标投影。视口轴、深度跨度或齐次 w 的绝对值须大于 epsilon。
 * 无效容差、非有限输入或结果均返回 false 并清零输出。成功包括屏幕外及负 w 的点。 */
template <clip_depth Depth = clip_depth::zero_to_one, typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool
try_project_point(const mat4_t<T>& view_projection_matrix, rect_t<T> viewport, vec3_t<T> point,
                  vec3_t<T>& output, T min_depth = T{}, T max_depth = T{1},
                  T epsilon = static_cast<T>(0.000001)) noexcept {
  if (!detail::valid_viewport(viewport, max_depth - min_depth, epsilon)) {
    output = vec3_t<T>{0};
    return false;
  }
  const vec4_t<T> clip = view_projection_matrix * vec4_t<T>{point.x, point.y, point.z, T{1}};
  if (!detail::finite_scalar(clip.w) || abs(clip.w) <= epsilon) {
    output = vec3_t<T>{0};
    return false;
  }
  output = detail::clip_to_viewport<Depth>(clip, viewport, min_depth, max_depth);
  if (!detail::finite_scalar(output.x) || !detail::finite_scalar(output.y) ||
      !detail::finite_scalar(output.z)) {
    output = vec3_t<T>{0};
    return false;
  }
  return true;
}

/** @brief 使用已经求好的 inverse view-projection 把 viewport 坐标反投影为世界坐标。 */
template <clip_depth Depth = clip_depth::zero_to_one, typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool
try_unproject_point(const mat4_t<T>& inverse_view_projection, rect_t<T> viewport, vec3_t<T> point,
                    vec3_t<T>& output, T min_depth = T{}, T max_depth = T{1},
                    T epsilon = static_cast<T>(0.000001)) noexcept {
  const T depth_span = max_depth - min_depth;
  if (!detail::valid_viewport(viewport, depth_span, epsilon)) {
    output = vec3_t<T>{0};
    return false;
  }

  const T ndc_x = ((point.x - viewport.position.x) / viewport.size.x) * T{2} - T{1};
  const T ndc_y = ((point.y - viewport.position.y) / viewport.size.y) * T{2} - T{1};
  const T depth01 = (point.z - min_depth) / depth_span;
  const T ndc_z = Depth == clip_depth::zero_to_one ? depth01 : depth01 * T{2} - T{1};
  const vec4_t<T> world = inverse_view_projection * vec4_t<T>{ndc_x, ndc_y, ndc_z, T{1}};
  if (!detail::finite_scalar(world.w) || abs(world.w) <= epsilon) {
    output = vec3_t<T>{0};
    return false;
  }

  output = {world.x / world.w, world.y / world.w, world.z / world.w};
  if (!detail::finite_scalar(output.x) || !detail::finite_scalar(output.y) ||
      !detail::finite_scalar(output.z)) {
    output = vec3_t<T>{0};
    return false;
  }
  return true;
}

/** @brief 求逆 view-projection 后反投影 viewport 坐标。 */
template <clip_depth Depth = clip_depth::zero_to_one, typename T>
  requires std::is_floating_point_v<T>
[[nodiscard]] constexpr bool try_unproject_point_from_view_projection(
    const mat4_t<T>& view_projection_matrix, rect_t<T> viewport, vec3_t<T> point, vec3_t<T>& output,
    T min_depth = T{}, T max_depth = T{1}, T epsilon = static_cast<T>(0.000001)) noexcept {
  mat4_t<T> inverse_view_projection{0};
  if (!try_inverse(view_projection_matrix, inverse_view_projection, epsilon)) {
    output = vec3_t<T>{0};
    return false;
  }

  return try_unproject_point<Depth>(inverse_view_projection, viewport, point, output, min_depth,
                                    max_depth, epsilon);
}

[[nodiscard]] inline mat4 look_at_rh(vec3 eye, vec3 target, vec3 up) noexcept {
  return look_at<handedness::right>(eye, target, up);
}

[[nodiscard]] inline mat4 look_at_lh(vec3 eye, vec3 target, vec3 up) noexcept {
  return look_at<handedness::left>(eye, target, up);
}

[[nodiscard]] inline mat4 perspective_rh_zo(float fov_y, float aspect, float near_z,
                                            float far_z) noexcept {
  return perspective<handedness::right, clip_depth::zero_to_one>(fov_y, aspect, near_z, far_z);
}

[[nodiscard]] inline mat4 perspective_rh_no(float fov_y, float aspect, float near_z,
                                            float far_z) noexcept {
  return perspective<handedness::right, clip_depth::negative_one_to_one>(fov_y, aspect, near_z,
                                                                         far_z);
}

[[nodiscard]] inline mat4 perspective_lh_zo(float fov_y, float aspect, float near_z,
                                            float far_z) noexcept {
  return perspective<handedness::left, clip_depth::zero_to_one>(fov_y, aspect, near_z, far_z);
}

[[nodiscard]] inline mat4 perspective_lh_no(float fov_y, float aspect, float near_z,
                                            float far_z) noexcept {
  return perspective<handedness::left, clip_depth::negative_one_to_one>(fov_y, aspect, near_z,
                                                                        far_z);
}

[[nodiscard]] constexpr mat4 orthographic_rh_zo(float left, float right, float bottom, float top,
                                                float near_z, float far_z) noexcept {
  return orthographic<handedness::right, clip_depth::zero_to_one>(left, right, bottom, top, near_z,
                                                                  far_z);
}

[[nodiscard]] constexpr mat4 orthographic_rh_no(float left, float right, float bottom, float top,
                                                float near_z, float far_z) noexcept {
  return orthographic<handedness::right, clip_depth::negative_one_to_one>(left, right, bottom, top,
                                                                          near_z, far_z);
}

[[nodiscard]] constexpr mat4 orthographic_lh_zo(float left, float right, float bottom, float top,
                                                float near_z, float far_z) noexcept {
  return orthographic<handedness::left, clip_depth::zero_to_one>(left, right, bottom, top, near_z,
                                                                 far_z);
}

[[nodiscard]] constexpr mat4 orthographic_lh_no(float left, float right, float bottom, float top,
                                                float near_z, float far_z) noexcept {
  return orthographic<handedness::left, clip_depth::negative_one_to_one>(left, right, bottom, top,
                                                                         near_z, far_z);
}

} // namespace caors::math

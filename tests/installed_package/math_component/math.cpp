// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/projection.h"
#include "caors/math/transform.h"

#include <cmath>
#include <limits>

#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Math 缺少约定的 GLM 深度配置"
#endif

int main() {
  using namespace caors::math;
  const caors::transform pose{{0, 0, -3}, {0, 0, 1, 0}, {1, 1, 1}};
  const auto world = to_matrix(pose);
  const auto local = try_inverse_affine(world);
  const auto restored = try_decompose_trs(world);
  if (!local || !restored || !rotation_equivalent(-pose.rotation, restored->rotation) ||
      !nearly_equal(restored->scale, vec3{1}) ||
      !nearly_equal(*local * (world * vec4{1, 2, 3, 1}), vec4{1, 2, 3, 1}))
    return 4;
  // 可逆仿射不一定是刚体位姿。只接受分解成功且没有缩放或镜像的矩阵。
  const auto rigid = [](const mat4& matrix) {
    const auto parts = try_decompose_trs(matrix);
    return parts && nearly_equal(parts->scale, vec3{1});
  };
  auto shear = world;
  shear[1][0] = 0.5F;
  if (!rigid(world) || !try_inverse_affine(shear) || rigid(shear))
    return 6;
  for (float factor : {-1.0F, 2.0F}) {
    auto stretched = pose;
    stretched.scale.x = factor;
    if (!try_inverse_affine(to_matrix(stretched)) || rigid(to_matrix(stretched)))
      return 7;
  }
  const auto bounds = try_transform_aabb(world, aabb{vec3{-0.5F}, vec3{0.5F}});
  const auto reverse = try_reverse_z_perspective(1.0F, 1.0F, 1.0F, 10.0F);
  if (!bounds || !reverse ||
      classify(extract_reverse_z_frustum(*reverse), *bounds) != containment::inside)
    return 5;
  const auto ortho = try_orthographic(-2.0F, 2.0F, 0.0F, 4.0F, 0.0F, 8.0F);
  if (!ortho || *ortho * vec4{2, 4, -8, 1} != vec4{1, 1, 1, 1})
    return 1;
  const auto infinite = try_perspective(1.0F, 1.0F, 0.5F, std::numeric_limits<float>::infinity());
  if (!infinite || (*infinite)[2][2] != -1.0F || (*infinite)[3][2] != -0.5F)
    return 1;
  const auto projection = perspective(1.0F, 1.0F, 0.5F, 8.0F);
  const rect viewport{{0, 0}, {800, 600}};
  vec3 screen{1};
  if (try_project_point(projection, viewport, vec3{0}, screen) || screen != vec3{0})
    return 2;
  if (!try_project_point(projection, viewport, vec3{0, 0, -0.5F}, screen) ||
      !nearly_equal(screen, vec3{400, 300, 0}))
    return 3;
  const auto near_clip = projection * vec4{0.0F, 0.0F, -0.5F, 1.0F};
  const auto far_clip = projection * vec4{0.0F, 0.0F, -8.0F, 1.0F};
  return std::abs(near_clip.z / near_clip.w) < 1e-5F &&
                 std::abs(far_clip.z / far_clip.w - 1.0F) < 1e-5F
             ? 0
             : 1;
}

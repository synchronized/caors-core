// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/projection.h"

#include <cmath>
#include <limits>

#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Math 缺少约定的 GLM 深度配置"
#endif

int main() {
  using namespace caors::math;
  const auto ortho = try_orthographic(-2.0F, 2.0F, 0.0F, 4.0F, 0.0F, 8.0F);
  if (!ortho || *ortho * vec4{2, 4, -8, 1} != vec4{1, 1, 1, 1})
    return 1;
  const auto infinite = try_perspective(1.0F, 1.0F, 0.5F, std::numeric_limits<float>::infinity());
  if (!infinite || (*infinite)[2][2] != -1.0F || (*infinite)[3][2] != -0.5F)
    return 1;
  const auto projection = perspective(1.0F, 1.0F, 0.5F, 8.0F);
  const auto near_clip = projection * vec4{0.0F, 0.0F, -0.5F, 1.0F};
  const auto far_clip = projection * vec4{0.0F, 0.0F, -8.0F, 1.0F};
  return std::abs(near_clip.z / near_clip.w) < 1e-5F &&
                 std::abs(far_clip.z / far_clip.w - 1.0F) < 1e-5F
             ? 0
             : 1;
}

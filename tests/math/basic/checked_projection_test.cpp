// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/projection.h"

#include <catch2/catch_all.hpp>
#include <limits>

namespace {
using namespace caors::math;

template <handedness Hand, clip_depth Depth> void check_corners() {
  // Y 轴朝下，近面和远面按反向深度排列。
  const auto matrix = try_orthographic<Hand, Depth>(-2.0, 6.0, 8.0, 0.0, 9.0, 1.0);
  REQUIRE(matrix);
  const double sign = Hand == handedness::right ? -1.0 : 1.0;
  const double near_depth = Depth == clip_depth::zero_to_one ? 0.0 : -1.0;
  CHECK(nearly_equal(*matrix * dvec4{-2, 8, sign * 9, 1}, dvec4{-1, -1, near_depth, 1}));
  CHECK(nearly_equal(*matrix * dvec4{6, 0, sign, 1}, dvec4{1, 1, 1, 1}));
}

TEST_CASE("受检正交投影保留有向边界、手系与裁剪深度", "[math]") {
  check_corners<handedness::right, clip_depth::zero_to_one>();
  check_corners<handedness::left, clip_depth::zero_to_one>();
  check_corners<handedness::right, clip_depth::negative_one_to_one>();
  check_corners<handedness::left, clip_depth::negative_one_to_one>();
}

TEST_CASE("受检正交投影拒绝退化和非有限输入，允许可表示的大边界", "[math]") {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  CHECK_FALSE(try_orthographic(0.f, 0.f, -1.f, 1.f, 0.f, 1.f));
  CHECK_FALSE(try_orthographic(0.f, 1.f, 0.f, -0.f, 0.f, 1.f));
  CHECK_FALSE(try_orthographic(0.f, 1.f, -1.f, 1.f, 1.f, 1.f));
  CHECK_FALSE(try_orthographic(nan, 1.f, -1.f, 1.f, 0.f, 1.f));
  CHECK_FALSE(try_orthographic(0.f, 1.f, -1.f, 1.f, 0.f, inf));
  CHECK_FALSE(try_orthographic(0.f, std::numeric_limits<float>::denorm_min(), -1.f, 1.f, 0.f, 1.f));
  const double max = std::numeric_limits<double>::max();
  const auto wide = try_orthographic(-max, max, max / 2, max, -max, max);
  REQUIRE(wide);
  CHECK(nearly_equal(*wide * dvec4{-max, max / 2, max, 1}, dvec4{-1, -1, 0, 1}));
  CHECK(nearly_equal(*wide * dvec4{max, max, -max, 1}, dvec4{1, 1, 1, 1}));
}

TEST_CASE("受检反投影拒绝无限宽视口与溢出的深度跨度", "[math]") {
  const float inf = std::numeric_limits<float>::infinity();
  const float max = std::numeric_limits<float>::max();
  vec3 world{7};
  CHECK_FALSE(try_unproject_point(mat4{1}, rect{{0, 0}, {inf, 2}}, vec3{0}, world));
  CHECK(world == vec3{0});
  world = vec3{7};
  CHECK_FALSE(try_unproject_point_from_view_projection(mat4{1}, rect{{0, 0}, {2, 2}}, vec3{0},
                                                       world, -max, max));
  CHECK(world == vec3{0});
}
} // namespace

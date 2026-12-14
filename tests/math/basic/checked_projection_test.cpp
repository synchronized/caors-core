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

template <handedness Hand, clip_depth Depth> void check_perspective_planes() {
  constexpr double sign = Hand == handedness::right ? -1. : 1.;
  constexpr double near_depth = Depth == clip_depth::zero_to_one ? 0. : -1.;
  constexpr double inf = std::numeric_limits<double>::infinity();
  for (double far_z : {8., inf}) {
    const auto projection = try_perspective<Hand, Depth>(pi_v<double> / 2., 2., 1., far_z);
    REQUIRE(projection);
    const auto near_clip = *projection * dvec4{2., 1., sign, 1.};
    CHECK(nearly_equal(near_clip, dvec4{1., 1., near_depth, 1.}));
    const double distance = std::isinf(far_z) ? 1024. : far_z;
    const auto clip = *projection * dvec4{0., 0., sign * distance, 1.};
    CHECK(clip.w == distance);
    const double expected = std::isinf(far_z) ? 1. - (1. - near_depth) / distance : 1.;
    CHECK(nearly_equal(clip.z / clip.w, expected));
  }
}

TEST_CASE("反向透视保持近面精度并允许无限远面", "[math][reverse-z]") {
  constexpr double inf = std::numeric_limits<double>::infinity();
  for (double far_z : {8., inf}) {
    const auto right = try_reverse_z_perspective(1., 2., 1., far_z);
    const auto left = try_reverse_z_perspective<handedness::left>(1., 2., 1., far_z);
    REQUIRE(right);
    REQUIRE(left);
    for (double sign : {-1., 1.}) {
      const auto& matrix = sign < 0 ? *right : *left;
      const auto frustum = extract_reverse_z_frustum(matrix);
      const auto point = [&](double depth) {
        const dvec3 p{0, 0, sign * depth};
        return daabb{p, p};
      };
      CHECK(frustum.near_plane.signed_distance(dvec3{0, 0, sign * 0.5}) < 0);
      CHECK(classify(frustum, point(0.5)) == containment::outside);
      CHECK(classify(frustum, point(2.0)) == containment::inside);
      CHECK(classify(frustum, daabb{{-100, -1, -2}, {100, 1, 2}}) == containment::intersecting);
      if (far_z == inf) {
        CHECK(frustum.far_plane.normal == dvec3{0});
        CHECK(classify(frustum, point(1.e10)) == containment::inside);
      } else {
        CHECK(frustum.far_plane.signed_distance(dvec3{0, 0, sign * 9.0}) < 0);
        CHECK(classify(frustum, point(9.0)) == containment::outside);
      }
      const auto depth = [&](double d) {
        const auto clip = matrix * dvec4{0., 0., sign * d, 1.};
        return clip.z / clip.w;
      };
      CHECK(depth(1.) == Catch::Approx(1.));
      CHECK(depth(2.) < depth(1.));
      CHECK(depth(2.) > depth(8.));
      if (far_z == inf)
        CHECK(depth(1e20) == Catch::Approx(1e-20));
      else
        CHECK(std::abs(depth(far_z)) < 1e-15);
    }
  }
  // 逐组传入，避免 MSVC 在优化无效常量参数时对校验后的除法误报 C4723。
  constexpr double invalid[][4] = {
      {1., 1., 1., 1.},
      {1., 0., 1., inf},
      {0., 1., 1., inf},
      {1., 1., -1., inf},
      {1., 1., 1., std::numeric_limits<double>::quiet_NaN()},
      {1., 1., std::numeric_limits<double>::min(), std::numeric_limits<double>::max()},
  };
  for (const auto& [fov, aspect, near_z, far_z] : invalid) {
    CAPTURE(fov, aspect, near_z, far_z);
    CHECK_FALSE(try_reverse_z_perspective(fov, aspect, near_z, far_z));
  }
}

TEST_CASE("受检透视投影保留四种坐标约定下的有限与无限远面", "[math]") {
  check_perspective_planes<handedness::right, clip_depth::zero_to_one>();
  check_perspective_planes<handedness::left, clip_depth::zero_to_one>();
  check_perspective_planes<handedness::right, clip_depth::negative_one_to_one>();
  check_perspective_planes<handedness::left, clip_depth::negative_one_to_one>();
}

TEST_CASE("受检透视投影仅允许远面取正无穷，并拒绝退化相机", "[math]") {
  const float inf = std::numeric_limits<float>::infinity();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (float v : {nan, inf, -inf, 0.f, -1.f}) {
    CHECK_FALSE(try_perspective(v, 1.f, 1.f, 2.f));
    CHECK_FALSE(try_perspective(1.f, v, 1.f, 2.f));
    CHECK_FALSE(try_perspective(1.f, 1.f, v, 2.f));
  }
  for (float far_z : {nan, -inf, -1.f, 0.5f, 1.f})
    CHECK_FALSE(try_perspective(1.f, 1.f, 1.f, far_z));
  CHECK_FALSE(try_perspective(pi, 1.f, 1.f, 2.f));
  CHECK_FALSE(try_perspective(4.f, 1.f, 1.f, 2.f));
  CHECK(try_perspective(1.f, 1.f, 1.f, inf));
}

TEST_CASE("受检透视投影容纳可表示的极值并拒绝系数溢出", "[math]") {
  const double max = std::numeric_limits<double>::max();
  const double tiny = std::numeric_limits<double>::min();
  for (double near_z : {tiny, max / 4.}) {
    const auto projection = try_perspective(1., 1., near_z, near_z * 2.);
    REQUIRE(projection);
    CHECK((*projection)[2][2] == -2.);
    CHECK((*projection)[3][2] == -2. * near_z);
  }
  CHECK_FALSE(try_perspective(std::numeric_limits<double>::denorm_min(), 1., 1., 2.));
  CHECK_FALSE(try_perspective(1., std::numeric_limits<double>::denorm_min(), 1., 2.));
  CHECK_FALSE(try_perspective(std::nextafter(pi_v<double>, 0.), max, 1., 2.));
  CHECK_FALSE(try_perspective<handedness::left, clip_depth::negative_one_to_one>(
      1., 1., max, std::numeric_limits<double>::infinity()));
  CHECK_FALSE(try_perspective(1., 1., max * 0.75, max));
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

TEST_CASE("受检投影保持屏幕外坐标、翻转视口和深度约定", "[math]") {
  const drect viewport{{10., 100.}, {80., -40.}};
  const dvec3 world{2., 0.5, -0.5};
  dvec3 screen{}, recovered{};
  REQUIRE(try_project_point<clip_depth::negative_one_to_one>(dmat4{1}, viewport, world, screen, 1.,
                                                             0.));
  CHECK(nearly_equal(screen, dvec3{130., 70., 0.75}));
  REQUIRE(try_unproject_point<clip_depth::negative_one_to_one>(dmat4{1}, viewport, screen,
                                                               recovered, 1., 0.));
  CHECK(nearly_equal(recovered, world));
  mat4 negative_w{1};
  negative_w[3][3] = -1.f;
  vec3 projected{};
  REQUIRE(try_project_point(negative_w, rect{{0, 0}, {2, 2}}, vec3{1, 0, 0.5f}, projected));
  CHECK(nearly_equal(projected, vec3{0, 1, -0.5f}));
}

TEST_CASE("受检投影拒绝相机平面、退化视口与非有限坐标", "[math]") {
  const rect viewport{{0, 0}, {2, 2}};
  const float inf = std::numeric_limits<float>::infinity();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const auto rejected = [&](mat4 matrix, rect area, vec3 point, float near_z, float far_z,
                            float epsilon) {
    vec3 out{7};
    CHECK_FALSE(try_project_point(matrix, area, point, out, near_z, far_z, epsilon));
    CHECK(out == vec3{0});
  };
  mat4 camera{1};
  camera[3][3] = 0.f;
  rejected(camera, viewport, {}, 0.f, 1.f, 0.f);
  camera[3][3] = 0.125f;
  rejected(camera, viewport, {}, 0.f, 1.f, 0.125f);
  rejected(mat4{1}, {{0, 0}, {0, 2}}, {}, 0.f, 1.f, 0.f);
  rejected(mat4{1}, {{0, 0}, {2, 2}}, {}, 1.f, 1.f, 0.f);
  rejected(mat4{1}, viewport, {}, 0.f, 1.f, -1.f);
  rejected(mat4{1}, viewport, {}, 0.f, 1.f, nan);
  rejected(mat4{1}, viewport, {inf, 0, 0}, 0.f, 1.f, 0.f);
  mat4 invalid{1};
  invalid[1][0] = nan;
  rejected(invalid, viewport, {1, 1, 1}, 0.f, 1.f, 0.f);
  rejected(mat4{1}, viewport, {std::numeric_limits<float>::max(), 0, 0}, 0.f, 1.f, 0.f);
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

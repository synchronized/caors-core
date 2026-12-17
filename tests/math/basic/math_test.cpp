// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math.h"

#include <catch2/catch_all.hpp>
#include <limits>

namespace {

[[nodiscard]] float ndc_z(caors::math::vec4 value) noexcept { return value.z / value.w; }

} // namespace

TEST_CASE("math - vector operations provide common arithmetic", "[math]") {
  const caors::math::vec3 left{1.0F, 2.0F, 3.0F};
  const caors::math::vec3 right{4.0F, 5.0F, 6.0F};

  CHECK(left + right == caors::math::vec3{5.0F, 7.0F, 9.0F});
  CHECK(right - left == caors::math::vec3{3.0F, 3.0F, 3.0F});
  CHECK(left * 2.0F == caors::math::vec3{2.0F, 4.0F, 6.0F});
  CHECK(caors::math::dot(left, right) == Catch::Approx(32.0F));
  CHECK(caors::math::cross(left, right) == caors::math::vec3{-3.0F, 6.0F, -3.0F});
  CHECK(caors::math::length(caors::math::vec2{3.0F, 4.0F}) == Catch::Approx(5.0F));
  CHECK(caors::math::nearly_equal(caors::math::normalized(caors::math::vec3{0.0F, 3.0F, 4.0F}),
                                  caors::math::vec3{0.0F, 0.6F, 0.8F}));
}

TEST_CASE("math - vector and matrix aliases cover common scalar types", "[math]") {
  const caors::math::dvec2 precise{1.5, 2.5};
  CHECK(caors::math::dot(precise, caors::math::dvec2{2.0, 4.0}) == Catch::Approx(13.0));
  CHECK(caors::math::length(caors::math::dvec2{6.0, 8.0}) == Catch::Approx(10.0));

  const caors::math::ivec2 grid{2, 4};
  CHECK(grid + caors::math::ivec2{3, 5} == caors::math::ivec2{5, 9});
  CHECK(grid * 2 == caors::math::ivec2{4, 8});

  const caors::math::irect pixels{{10, 20}, {128, 64}};
  CHECK(pixels.contains(caors::math::ivec2{138, 84}));
  CHECK_FALSE(pixels.contains(caors::math::ivec2{139, 84}));

  const caors::math::dmat4 identity{1};
  CHECK(identity * caors::math::dvec4{1.0, 2.0, 3.0, 1.0} ==
        caors::math::dvec4{1.0, 2.0, 3.0, 1.0});
}

TEST_CASE("math - quaternion rotates vectors", "[math]") {
  constexpr float half_pi = 1.57079632679F;
  const caors::math::quat rotation = glm::angleAxis(half_pi, caors::math::vec3{0.0F, 0.0F, 1.0F});

  const caors::math::vec3 rotated =
      caors::math::rotate(rotation, caors::math::vec3{1.0F, 0.0F, 0.0F});

  CHECK(caors::math::nearly_equal(rotated, caors::math::vec3{0.0F, 1.0F, 0.0F}));
}

TEST_CASE("math - matrix identity preserves vectors", "[math]") {
  const caors::math::mat3 identity3{1};
  const caors::math::mat4 identity4{1};

  CHECK(identity3 * caors::math::vec3{1.0F, 2.0F, 3.0F} == caors::math::vec3{1.0F, 2.0F, 3.0F});
  CHECK(identity4 * caors::math::vec4{1.0F, 2.0F, 3.0F, 1.0F} ==
        caors::math::vec4{1.0F, 2.0F, 3.0F, 1.0F});
  CHECK(identity4 * identity4 == identity4);
}

TEST_CASE("math - matrix inverse recovers identity for affine transforms", "[math]") {
  const caors::math::mat4 transform =
      caors::math::translation(caors::math::vec3{1.0F, 2.0F, 3.0F}) *
      caors::math::scaling(caors::math::vec3{2.0F, 3.0F, 4.0F});

  caors::math::mat4 inverse{0};
  REQUIRE(caors::math::try_inverse(transform, inverse));
  CHECK(caors::math::nearly_equal(transform * inverse, caors::math::mat4{1}));

  caors::math::mat4 singular{1};
  singular[3][3] = 0.0F;
  CHECK_FALSE(caors::math::try_inverse(singular, inverse));
  CHECK(inverse == caors::mat4{0});
}

TEST_CASE("math - rect and aabb expose containment helpers", "[math]") {
  const caors::math::rect rectangle{{10.0F, 20.0F}, {100.0F, 50.0F}};
  CHECK(rectangle.contains(caors::math::vec2{10.0F, 20.0F}));
  CHECK(rectangle.contains(caors::math::vec2{110.0F, 70.0F}));
  CHECK_FALSE(rectangle.contains(caors::math::vec2{111.0F, 70.0F}));
  CHECK(rectangle.center() == caors::math::vec2{60.0F, 45.0F});

  const caors::math::aabb bounds = caors::math::aabb::from_center_size(
      caors::math::vec3{0.0F, 0.0F, 0.0F}, caors::math::vec3{2.0F, 4.0F, 6.0F});
  CHECK(bounds.min == caors::math::vec3{-1.0F, -2.0F, -3.0F});
  CHECK(bounds.max == caors::math::vec3{1.0F, 2.0F, 3.0F});
  CHECK(bounds.contains(caors::math::vec3{1.0F, 0.0F, 0.0F}));
  CHECK_FALSE(bounds.contains(caors::math::vec3{1.1F, 0.0F, 0.0F}));
}

TEST_CASE("math - helpers provide common scalar and vector utilities", "[math]") {
  CHECK(caors::math::radians(180.0F) == Catch::Approx(caors::math::pi));
  CHECK(caors::math::degrees(caors::math::half_pi) == Catch::Approx(90.0F));
  CHECK(caors::math::clamp(2.0F, 0.0F, 1.0F) == Catch::Approx(1.0F));
  CHECK(caors::math::lerp(10.0F, 20.0F, 0.25F) == Catch::Approx(12.5F));
  CHECK(caors::math::smoothstep(0.0F, 1.0F, 0.5F) == Catch::Approx(0.5F));
  CHECK(
      caors::math::min(caors::math::vec3{2.0F, 4.0F, 1.0F}, caors::math::vec3{1.0F, 5.0F, 3.0F}) ==
      caors::math::vec3{1.0F, 4.0F, 1.0F});
}

TEST_CASE("math - transforms use column-major storage and column-vector semantics", "[math]") {
  const caors::math::mat4 transform =
      caors::math::trs(caors::math::vec3{10.0F, 20.0F, 30.0F},
                       glm::angleAxis(caors::math::half_pi, caors::math::vec3{0.0F, 0.0F, 1.0F}),
                       caors::math::vec3{2.0F, 2.0F, 2.0F});

  const caors::math::vec3 point =
      caors::math::transform_point(transform, caors::math::vec3{1.0F, 0.0F, 0.0F});
  const caors::math::vec3 vector =
      caors::math::transform_vector(transform, caors::math::vec3{1.0F, 0.0F, 0.0F});

  CHECK(caors::math::nearly_equal(point, caors::math::vec3{10.0F, 22.0F, 30.0F}));
  CHECK(caors::math::nearly_equal(vector, caors::math::vec3{0.0F, 2.0F, 0.0F}));
  CHECK(caors::math::nearly_equal(
      caors::math::transform_direction(transform, caors::math::vec3{1.0F, 0.0F, 0.0F}),
      caors::math::vec3{0.0F, 1.0F, 0.0F}));
}

TEST_CASE("math - parent scale and child rotation produce a reflected sheared world matrix",
          "[math]") {
  using namespace caors::math;
  const mat4 parent = trs(vec3{10, 20, 30}, quat{1, 0, 0, 0}, vec3{-2, 1, 0.5F});
  const mat4 local =
      trs(vec3{1, 2, 3}, glm::angleAxis(radians(45.0F), vec3{0, 0, 1}), vec3{1, 1, 1});
  const mat4 world = parent * local;
  CHECK(nearly_equal(transform_point(world, vec3{0}), vec3{8, 22, 31.5F}));

  const vec3 world_x = transform_vector(world, vec3{1, 0, 0});
  const vec3 world_y = transform_vector(world, vec3{0, 1, 0});
  CHECK(dot(world_x, world_y) == Catch::Approx(-1.5F));
  CHECK(cross(world_x, world_y).z == Catch::Approx(-2.0F));
}

TEST_CASE("math - projection templates map depth by handedness and clip range", "[math]") {
  constexpr float near_z = 1.0F;
  constexpr float far_z = 10.0F;

  const caors::math::mat4 rh_zo =
      caors::math::perspective_rh_zo(caors::math::half_pi, 1.0F, near_z, far_z);
  CHECK(caors::math::perspective(caors::math::half_pi, 1.0F, near_z, far_z) == rh_zo);
  CHECK(ndc_z(rh_zo * caors::math::vec4{0.0F, 0.0F, -near_z, 1.0F}) == Catch::Approx(0.0F));
  CHECK(ndc_z(rh_zo * caors::math::vec4{0.0F, 0.0F, -far_z, 1.0F}) == Catch::Approx(1.0F));

  const caors::math::mat4 rh_no =
      caors::math::perspective_rh_no(caors::math::half_pi, 1.0F, near_z, far_z);
  CHECK(ndc_z(rh_no * caors::math::vec4{0.0F, 0.0F, -near_z, 1.0F}) == Catch::Approx(-1.0F));
  CHECK(ndc_z(rh_no * caors::math::vec4{0.0F, 0.0F, -far_z, 1.0F}) == Catch::Approx(1.0F));

  const caors::math::mat4 lh_zo =
      caors::math::perspective_lh_zo(caors::math::half_pi, 1.0F, near_z, far_z);
  CHECK(ndc_z(lh_zo * caors::math::vec4{0.0F, 0.0F, near_z, 1.0F}) == Catch::Approx(0.0F));
  CHECK(ndc_z(lh_zo * caors::math::vec4{0.0F, 0.0F, far_z, 1.0F}) == Catch::Approx(1.0F));

  const caors::math::mat4 lh_no =
      caors::math::perspective_lh_no(caors::math::half_pi, 1.0F, near_z, far_z);
  CHECK(ndc_z(lh_no * caors::math::vec4{0.0F, 0.0F, near_z, 1.0F}) == Catch::Approx(-1.0F));
  CHECK(ndc_z(lh_no * caors::math::vec4{0.0F, 0.0F, far_z, 1.0F}) == Catch::Approx(1.0F));
}

TEST_CASE("无限远透视保留近面和侧面剔除", "[math][projection][frustum]") {
  using namespace caors::math;
  const auto check = []<handedness Hand, clip_depth Depth>() {
    CAPTURE(static_cast<int>(Hand), static_cast<int>(Depth));
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float sign = Hand == handedness::right ? -1.0F : 1.0F;
    constexpr float near_depth = Depth == clip_depth::zero_to_one ? 0.0F : -1.0F;
    const mat4 projection = perspective<Hand, Depth>(half_pi, 1.0F, 2.0F, infinity);
    for (int col = 0; col < 4; ++col)
      for (int row = 0; row < 4; ++row)
        REQUIRE(std::isfinite(projection[col][row]));
    CHECK(ndc_z(projection * vec4{0, 0, sign * 2, 1}) == near_depth);
    CHECK(ndc_z(projection * vec4{0, 0, sign * 4, 1}) == (near_depth + 1) / 2);

    const vec3 eye{4, 2, -3};
    const auto frustum_at = [&](float far_z) {
      const mat4 vp = perspective_view_projection<Hand, Depth>(
          eye, eye + vec3{1, 0, 0}, vec3{0, 1, 0}, half_pi, 1.0F, 2.0F, far_z);
      return extract_frustum<Depth>(vp);
    };
    const frustum finite = frustum_at(20);
    const frustum unlimited = frustum_at(infinity);
    CHECK(unlimited.far_plane.normal == vec3{0});
    const auto check_visible = [](const frustum& clip, vec3 point, bool visible) {
      CAPTURE(point.x, point.y, point.z);
      CHECK(contains(clip, point) == visible);
      CHECK(intersects(clip, sphere{point, 0.25F}) == visible);
      CHECK(classify(clip, aabb{point - vec3{0.25F}, point + vec3{0.25F}}) ==
            (visible ? containment::inside : containment::outside));
    };
    const vec3 distant = eye + vec3{100000, 0, 0};
    check_visible(finite, distant, false);
    check_visible(unlimited, distant, true);
    check_visible(unlimited, eye + vec3{1, 0, 0}, false);
    for (const float side : {-10.0F, 10.0F}) {
      check_visible(unlimited, eye + vec3{4, side, 0}, false);
      check_visible(unlimited, eye + vec3{4, 0, side}, false);
    }
  };
  check.template operator()<handedness::right, clip_depth::zero_to_one>();
  check.template operator()<handedness::right, clip_depth::negative_one_to_one>();
  check.template operator()<handedness::left, clip_depth::zero_to_one>();
  check.template operator()<handedness::left, clip_depth::negative_one_to_one>();
}

TEST_CASE("math - orthographic helpers map depth by handedness and clip range", "[math]") {
  constexpr float near_z = 1.0F;
  constexpr float far_z = 10.0F;

  const caors::math::mat4 rh_zo =
      caors::math::orthographic_rh_zo(-1.0F, 1.0F, -1.0F, 1.0F, near_z, far_z);
  CHECK((rh_zo * caors::math::vec4{0.0F, 0.0F, -near_z, 1.0F}).z == Catch::Approx(0.0F));
  CHECK((rh_zo * caors::math::vec4{0.0F, 0.0F, -far_z, 1.0F}).z == Catch::Approx(1.0F));

  const caors::math::mat4 rh_no =
      caors::math::orthographic_rh_no(-1.0F, 1.0F, -1.0F, 1.0F, near_z, far_z);
  CHECK((rh_no * caors::math::vec4{0.0F, 0.0F, -near_z, 1.0F}).z == Catch::Approx(-1.0F));
  CHECK((rh_no * caors::math::vec4{0.0F, 0.0F, -far_z, 1.0F}).z == Catch::Approx(1.0F));

  const caors::math::mat4 lh_zo =
      caors::math::orthographic_lh_zo(-1.0F, 1.0F, -1.0F, 1.0F, near_z, far_z);
  CHECK((lh_zo * caors::math::vec4{0.0F, 0.0F, near_z, 1.0F}).z == Catch::Approx(0.0F));
  CHECK((lh_zo * caors::math::vec4{0.0F, 0.0F, far_z, 1.0F}).z == Catch::Approx(1.0F));

  const caors::math::mat4 lh_no =
      caors::math::orthographic_lh_no(-1.0F, 1.0F, -1.0F, 1.0F, near_z, far_z);
  CHECK((lh_no * caors::math::vec4{0.0F, 0.0F, near_z, 1.0F}).z == Catch::Approx(-1.0F));
  CHECK((lh_no * caors::math::vec4{0.0F, 0.0F, far_z, 1.0F}).z == Catch::Approx(1.0F));
}

TEST_CASE("math - look-at helpers encode right and left handed view spaces", "[math]") {
  const caors::math::mat4 right =
      caors::math::look_at_rh(caors::math::vec3{0}, caors::math::vec3{0.0F, 0.0F, -1.0F},
                              caors::math::vec3{0.0F, 1.0F, 0.0F});
  const caors::math::mat4 left =
      caors::math::look_at_lh(caors::math::vec3{0}, caors::math::vec3{0.0F, 0.0F, 1.0F},
                              caors::math::vec3{0.0F, 1.0F, 0.0F});

  CHECK(right == caors::math::mat4{1});
  CHECK(left == caors::math::mat4{1});

  const caors::math::vec3 eye{1.0F, 2.0F, 3.0F};
  const caors::math::mat4 moved_right = caors::math::look_at_rh(
      eye, caors::math::vec3{1.0F, 2.0F, 2.0F}, caors::math::vec3{0.0F, 1.0F, 0.0F});
  const caors::math::mat4 moved_left = caors::math::look_at_lh(
      eye, caors::math::vec3{1.0F, 2.0F, 4.0F}, caors::math::vec3{0.0F, 1.0F, 0.0F});

  CHECK(caors::math::nearly_equal(caors::math::transform_point(moved_right, eye),
                                  caors::math::vec3{0}));
  CHECK(caors::math::nearly_equal(
      caors::math::transform_point(moved_right, caors::math::vec3{1.0F, 2.0F, 2.0F}),
      caors::math::vec3{0.0F, 0.0F, -1.0F}));
  CHECK(caors::math::nearly_equal(caors::math::transform_point(moved_left, eye),
                                  caors::math::vec3{0}));
  CHECK(caors::math::nearly_equal(
      caors::math::transform_point(moved_left, caors::math::vec3{1.0F, 2.0F, 4.0F}),
      caors::math::vec3{0.0F, 0.0F, 1.0F}));
}

TEST_CASE("math - view projection helpers project and unproject points", "[math]") {
  const caors::math::mat4 view_projection =
      caors::math::perspective_view_projection<caors::math::handedness::right,
                                               caors::math::clip_depth::zero_to_one>(
          caors::math::vec3{0}, caors::math::vec3{0.0F, 0.0F, -1.0F},
          caors::math::vec3{0.0F, 1.0F, 0.0F}, caors::math::half_pi, 4.0F / 3.0F, 1.0F, 10.0F);
  const caors::math::rect viewport{{0.0F, 0.0F}, {800.0F, 600.0F}};
  const caors::math::vec3 world{0.0F, 0.0F, -5.0F};

  const caors::math::vec3 screen = caors::math::project_point<caors::math::clip_depth::zero_to_one>(
      view_projection, viewport, world);
  CHECK(screen.x == Catch::Approx(400.0F));
  CHECK(screen.y == Catch::Approx(300.0F));

  caors::math::vec3 unprojected{0};
  REQUIRE(
      caors::math::try_unproject_point_from_view_projection<caors::math::clip_depth::zero_to_one>(
          view_projection, viewport, screen, unprojected));
  CHECK(caors::math::nearly_equal(unprojected, world, 0.0001F));
}

TEST_CASE("math - frustum extraction exposes culling planes", "[math]") {
  const caors::math::frustum clip =
      caors::math::extract_frustum<caors::math::clip_depth::negative_one_to_one>(
          caors::math::mat4{1});
  CHECK(caors::math::contains(clip, caors::math::vec3{0}));
  CHECK_FALSE(caors::math::contains(clip, caors::math::vec3{2.0F, 0.0F, 0.0F}));
  CHECK(caors::math::intersects(clip, caors::math::sphere{{0.0F, 0.0F, 0.0F}, 0.5F}));
  CHECK_FALSE(caors::math::intersects(clip, caors::math::sphere{{3.0F, 0.0F, 0.0F}, 0.5F}));
  CHECK(
      caors::math::intersects(clip, caors::math::aabb{{-0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, 0.5F}}));
  CHECK_FALSE(
      caors::math::intersects(clip, caors::math::aabb{{2.0F, 2.0F, 2.0F}, {3.0F, 3.0F, 3.0F}}));

  const caors::math::frustum depth01 =
      caors::math::extract_frustum<caors::math::clip_depth::zero_to_one>(caors::math::mat4{1});
  CHECK(caors::math::contains(depth01, caors::math::vec3{0.0F, 0.0F, 0.5F}));
  CHECK_FALSE(caors::math::contains(depth01, caors::math::vec3{0.0F, 0.0F, -0.1F}));
}

TEST_CASE("视锥六个闭合裁剪面对包围盒使用同一分类规则", "[math][frustum]") {
  using namespace caors::math;
  const auto clip = extract_frustum<clip_depth::negative_one_to_one>(mat4{1});
  const auto check = [&](const daabb& box, containment expected) {
    CHECK(classify(clip, box) == expected);
    CHECK(intersects(clip, box) == (expected != containment::outside));
  };
  check(daabb::empty(), containment::outside);
  check({dvec3{-1}, dvec3{1}}, containment::inside);
  check({dvec3{-2}, dvec3{2}}, containment::intersecting);
  for (int axis = 0; axis < 3; ++axis) {
    for (double sign : {-1.0, 1.0}) {
      CAPTURE(axis, sign);
      const auto box_at = [&](double position, double half_width) {
        daabb box{dvec3{-0.25}, dvec3{0.25}};
        box.min[axis] = sign * position - half_width;
        box.max[axis] = sign * position + half_width;
        return box;
      };
      check(box_at(0.75, 0.25), containment::inside);
      check(box_at(1.0, 0.0), containment::inside);
      check(box_at(1.0, 0.25), containment::intersecting);
      check(box_at(1.25, 0.25), containment::intersecting);
      check(box_at(1.25 + 1e-12, 0.25), containment::outside);
    }
  }
}

TEST_CASE("斜裁剪面按各轴法线符号选取包围盒角点", "[math][frustum]") {
  using namespace caors::math;
  auto clip = extract_frustum<clip_depth::negative_one_to_one>(mat4{1});
  clip.near_plane = plane::from_point_normal(vec3{0}, vec3{1, -1, 1});
  CHECK(classify(clip, aabb{{0.5F, 0, 0.5F}, {1, 0.5F, 1}}) == containment::inside);
  CHECK(classify(clip, aabb{{0, 0, 0}, {0.5F, 1, 0.25F}}) == containment::intersecting);
  CHECK(classify(clip, aabb{{-1, 0.5F, -1}, {0, 1, 0}}) == containment::outside);
  // 跨过左面后，仍须检查能否被后续平面完全剔除。
  CHECK(classify(clip, aabb{{-2, 2, 0}, {0, 3, 1}}) == containment::outside);
}

TEST_CASE("空盒与原点、平面和其他零体积包围盒可以区分", "[math][aabb]") {
  using namespace caors::math;
  constexpr aabb origin{};
  static_assert(!origin.is_empty() && aabb::empty().is_empty());
  CHECK(origin.contains(vec3{0}));
  CHECK(intersects(origin, origin));
  const iaabb flat{{-2, 0, 0}, {2, 0, 3}};
  CHECK_FALSE(flat.is_empty());
  const aabb inverted{{-4, 2, -4}, {4, 1, 4}};
  for (const auto empty : {aabb::empty(), inverted}) {
    CHECK(empty.is_empty());
    CHECK(empty.size() == vec3{0});
    CHECK(empty.center() == vec3{0});
    CHECK_FALSE(empty.contains(vec3{0}));
    CHECK_FALSE(intersects(empty, aabb{vec3{-5}, vec3{5}}));
    CHECK_FALSE(intersects(origin, empty));
    CHECK_FALSE(intersects(frustum{}, empty));
    CHECK(contains(flat, empty));
    CHECK(contains(empty, empty));
    CHECK_FALSE(contains(empty, flat));
    CHECK(merge(empty, flat) == flat);
    CHECK(merge(flat, empty) == flat);
    CHECK(merge(empty, empty) == aabb::empty());
    const dvec3 point{-3, 8, -1};
    CHECK(expanded(empty, point) == daabb{point, point});
  }
}

TEST_CASE("仿射变换的包围盒与八个变换角点的极值一致", "[math][aabb]") {
  using namespace caors::math;
  const iaabb local{{-4, 2, 1}, {2, 7, 5}};
  mat4 matrix{1};
  SECTION("平移") { matrix = translation(vec3{8, -3, 4}); }
  SECTION("旋转和非均匀负缩放") {
    matrix = rotation_y(0.7F) * scaling(vec3{-2, 0.5F, 3});
  }
  SECTION("父子组合产生剪切") {
    matrix = translation(vec3{3, 1, -8}) * scaling(vec3{-2, 3, 0.5F}) * rotation_z(1.1F);
  }
  SECTION("零缩放压成平面") { matrix = scaling(vec3{0, 1, 2}); }
  const auto world = transform_aabb(matrix, local);
  const vec3 first = transform_point(matrix, vec3{local.min});
  aabb expected{first, first};
  for (int x : {local.min.x, local.max.x}) {
    for (int y : {local.min.y, local.max.y}) {
      for (int z : {local.min.z, local.max.z}) {
        const auto corner = transform_point(matrix, vec3{x, y, z});
        CHECK(world.contains(corner));
        expected = expanded(expected, corner);
      }
    }
  }
  CHECK(nearly_equal(world, expected));
  CHECK(transform_aabb(matrix, aabb::empty()).is_empty());
  CHECK(transform_aabb(matrix, aabb{}) == aabb{vec3{matrix[3]}, vec3{matrix[3]}});
}

TEST_CASE("math - geometry helpers cover common bounds operations", "[math]") {
  using namespace caors::math;
  const sphere invalid{{0, 0, 0}, -1};
  CHECK_FALSE(intersects(invalid, sphere{}));
  CHECK_FALSE(intersects(plane{}, invalid));
  CHECK_FALSE(intersects(extract_frustum(mat4{1}), invalid));
  CHECK(contains(aabb{vec3{0}, vec3{1}}, dvec3{1}));
  CHECK_FALSE(contains(aabb{vec3{0}, vec3{1}}, dvec3{1.00000000001}));
  const caors::math::aabb left{{0.0F, 0.0F, 0.0F}, {2.0F, 2.0F, 2.0F}};
  const caors::math::aabb right{{1.0F, 1.0F, 1.0F}, {3.0F, 3.0F, 3.0F}};
  const caors::math::aabb outside{{4.0F, 4.0F, 4.0F}, {5.0F, 5.0F, 5.0F}};

  CHECK(caors::math::intersects(left, right));
  CHECK_FALSE(caors::math::intersects(left, outside));
  CHECK(caors::math::merge(left, outside) ==
        caors::math::aabb{{0.0F, 0.0F, 0.0F}, {5.0F, 5.0F, 5.0F}});
  CHECK(caors::math::expanded(left, caors::math::vec3{-1.0F, 1.0F, 4.0F}) ==
        caors::math::aabb{{-1.0F, 0.0F, 0.0F}, {2.0F, 2.0F, 4.0F}});

  const caors::math::plane ground = caors::math::plane::from_point_normal(
      caors::math::vec3{0}, caors::math::vec3{0.0F, 1.0F, 0.0F});
  CHECK(ground.signed_distance(caors::math::vec3{0.0F, 2.0F, 0.0F}) == Catch::Approx(2.0F));
  CHECK(caors::math::intersects(ground, caors::math::sphere{{0.0F, 0.5F, 0.0F}, 1.0F}));

  const caors::math::dplane precise_ground = caors::math::dplane::from_point_normal(
      caors::math::dvec3{0}, caors::math::dvec3{0.0, 1.0, 0.0});
  CHECK(precise_ground.signed_distance(caors::math::dvec3{0.0, 2.5, 0.0}) == Catch::Approx(2.5));
  CHECK(precise_ground.signed_distance(caors::math::vec3{0.0F, 1.5F, 0.0F}) == Catch::Approx(1.5));
  CHECK(caors::math::intersects(precise_ground, caors::math::dsphere{{0.0, 0.5, 0.0}, 1.0}));

  const caors::math::dray ray{{1.0, 2.0, 3.0}, {0.0, 0.0, -1.0}};
  CHECK(ray.origin == caors::math::dvec3{1.0, 2.0, 3.0});
  CHECK(ray.direction == caors::math::dvec3{0.0, 0.0, -1.0});
}

TEST_CASE("math - traits expose scalar and component access", "[math]") {
  caors::math::vec3 value{1.0F, 2.0F, 3.0F};
  CHECK(caors::math::vector_traits<caors::math::vec3>::size == 3U);
  CHECK(caors::math::vector_traits<caors::math::vec3>::get(value, 1U) == 2.0F);
  caors::math::vector_traits<caors::math::vec3>::get(value, 2U) = 4.0F;
  CHECK(value.z == 4.0F);

  caors::math::mat4 matrix{1};
  CHECK(caors::math::matrix_traits<caors::math::mat4>::rows == 4U);
  CHECK(caors::math::matrix_traits<caors::math::mat4>::columns == 4U);
  caors::math::matrix_traits<caors::math::mat4>::get(matrix, 0U, 3U) = 12.0F;
  CHECK(matrix[3][0] == 12.0F);

  caors::math::ray ray{};
  caors::math::ray_traits<caors::math::ray>::origin(ray) = caors::math::vec3{1.0F, 2.0F, 3.0F};
  CHECK(ray.origin == caors::math::vec3{1.0F, 2.0F, 3.0F});
  const caors::math::ray const_ray = ray;
  CHECK(caors::math::ray_traits<caors::math::ray>::origin(const_ray) ==
        caors::math::vec3{1.0F, 2.0F, 3.0F});

  const caors::math::sphere sphere{{1.0F, 2.0F, 3.0F}, 4.0F};
  CHECK(caors::math::sphere_traits<caors::math::sphere>::radius(sphere) == 4.0F);

  const caors::math::plane plane{{0.0F, 1.0F, 0.0F}, 2.0F};
  CHECK(caors::math::plane_traits<caors::math::plane>::distance(plane) == 2.0F);

  const caors::math::frustum frustum{};
  CHECK(caors::math::frustum_traits<caors::math::frustum>::near_plane(frustum) ==
        caors::math::plane{});
}

TEST_CASE("受检包围盒变换区分空盒、奇异仿射、投影及数值溢出", "[math][aabb]") {
  using namespace caors::math;
  const aabb box{vec3{-2}, vec3{2}};
  mat4 matrix{1};
  const iaabb integer_box{{-1, -2, -3}, {1, 2, 3}};
  const auto integral = try_transform_aabb(mat4{1.0F}, integer_box);
  REQUIRE(integral);
  CHECK(integral->min == vec3(-1, -2, -3));
  CHECK(integral->max == vec3(1, 2, 3));

  const auto empty = try_transform_aabb(matrix, aabb::empty());
  REQUIRE(empty);
  CHECK(empty->is_empty());
  matrix[0][0] = 0;
  const auto flat = try_transform_aabb(matrix, box);
  REQUIRE(flat);
  CHECK_FALSE(flat->is_empty());
  CHECK(flat->min.x == flat->max.x);
  matrix[0][0] = std::numeric_limits<float>::max();
  CHECK_FALSE(try_transform_aabb(matrix, box));
  matrix = mat4{1};
  matrix[1][3] = 0.125f;
  CHECK_FALSE(try_transform_aabb(matrix, box));
  matrix = mat4{1};
  auto bad = box;
  bad.min.x = std::numeric_limits<float>::infinity();
  CHECK_FALSE(try_transform_aabb(matrix, bad));
  matrix[3][2] = std::numeric_limits<float>::quiet_NaN();
  CHECK_FALSE(try_transform_aabb(matrix, aabb::empty()));
}

TEST_CASE("固定轴 XYZ 欧拉角以弧度输入，非交换旋转按 X、Y、Z 顺序执行", "[math]") {
  using namespace caors::math;
  constexpr double turn = 1.5707963267948966;
  const auto xy = try_from_euler_xyz(dvec3{turn, turn, 0});
  REQUIRE(xy);
  CHECK(nearly_equal(rotate(*xy, dvec3{0, 1, 0}), dvec3{1, 0, 0}));
  const auto yz = try_from_euler_xyz(vec3{0, float(turn), float(turn)});
  REQUIRE(yz);
  CHECK(nearly_equal(rotate(*yz, vec3{0, 0, 1}), vec3{0, 1, 0}));
  CHECK_FALSE(try_from_euler_xyz(vec3{0, 0, std::numeric_limits<float>::infinity()}));
  CHECK_FALSE(try_from_euler_xyz(dvec3{NAN, 0, 0}));
}

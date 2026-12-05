// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/config.h"
#include "caors/math/constants.h"
#include "caors/math/functions.h"
#include "caors/math/projection.h"
#include "caors/math/transform.h"

#include <catch2/catch_all.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <limits>
#include <type_traits>

static_assert(std::is_same_v<caors::vec2, glm::vec2>);
static_assert(std::is_same_v<caors::vec3, caors::math::vec3>);
static_assert(std::is_same_v<caors::dvec4, glm::dvec4>);
static_assert(std::is_same_v<caors::ivec3, glm::ivec3>);
static_assert(std::is_same_v<caors::uvec2, glm::uvec2>);
static_assert(std::is_same_v<caors::quat, glm::quat>);
static_assert(std::is_same_v<caors::mat2, glm::mat2>);
static_assert(std::is_same_v<caors::mat3, glm::mat3>);
static_assert(std::is_same_v<caors::mat4, glm::mat4>);
static_assert(std::is_same_v<caors::math::dquat, glm::dquat>);

TEST_CASE("math - quaternion rotation preserves component order and normalization", "[math][glm]") {
  const caors::quat q{4, 1, 2, 3};
  CHECK(caors::math::dot(q, caors::dquat{q}) == 30.0);
  const caors::vec3 axis{1, 0, 0};
  const caors::vec3 expected{2.0F / 15, 14.0F / 15, -1.0F / 3};
  CHECK(caors::math::nearly_equal(caors::math::rotate(q, axis), expected));
  CHECK(caors::math::rotate(caors::quat{0, 0, 0, 0}, axis) == axis);
}

TEST_CASE("世界坐标的六个单位方向遵循右手约定", "[math][glm]") {
  namespace dir = caors::math::direction;
  static_assert(dir::right.x == 1 && dir::up.y == 1 && dir::forward.z == -1);
  CHECK(dir::left == -dir::right);
  CHECK(dir::down == -dir::up);
  CHECK(dir::backward == -dir::forward);
  CHECK(glm::cross(dir::forward, dir::up) == dir::right);
  for (const auto axis : {dir::right, dir::left, dir::up, dir::down, dir::forward, dir::backward})
    CHECK(glm::dot(axis, axis) == 1.0F);
}

TEST_CASE("四元数插值按最短弧连接两个旋转", "[math][glm]") {
  using namespace caors::math;
  const quat start{1, 0, 0, 0};
  const quat end = glm::angleAxis(radians(120.0F), direction::up);
  const auto check_path = [&](auto interpolate) {
    for (float t : {0.0F, 0.25F, 0.5F, 1.0F}) {
      CAPTURE(t);
      const quat q = interpolate(start, end, t);
      CHECK(glm::length(q) == Catch::Approx(1));
      CHECK(nearly_equal(q, interpolate(start, -end, t)));
      CHECK(nearly_equal(interpolate(end, -end, t), end));
    }
    CHECK(nearly_equal(interpolate(start, -end, 0.0F), start));
    CHECK(nearly_equal(interpolate(start, -end, 1.0F), end));
  };
  check_path([](quat a, quat b, float t) { return slerp(a, b, t); });
  check_path([](quat a, quat b, float t) { return nlerp(a, b, t); });

  const quat quarter = slerp(start, end, 0.25F);
  CHECK(nearly_equal(quarter, glm::angleAxis(radians(30.0F), direction::up)));
  CHECK(nlerp(start, end, 0.25F).y < quarter.y);
  const dquat small = glm::angleAxis(1e-8, dvec3{direction::up});
  const dquat identity{1, 0, 0, 0};
  CHECK(slerp(identity, small, 0.5).y == Catch::Approx(2.5e-9).epsilon(1e-10));
  CHECK(nlerp(identity, small, 0.5).y == Catch::Approx(2.5e-9).epsilon(1e-10));
}

TEST_CASE("math - GLM vectors retain zero and integer normalization", "[math][glm]") {
  using namespace caors::math;
  const caors::vec3 zero{0};
  CHECK(normalized(zero) == zero);
  CHECK(dot(zero, zero) == 0.0F);
  const caors::ivec2 axis{3, 4};
  CHECK(caors::math::dot(axis, axis) == 25);
  CHECK(caors::math::length(axis) == 5.0);
  CHECK(nearly_equal(normalized(axis), caors::dvec2{0.6, 0.8}));
  CHECK(dot(axis, caors::dvec2{2, 3}) == 18.0);
  CHECK(min(axis, caors::ivec2{2, 6}) == caors::ivec2{2, 4});
  CHECK(abs(-axis) == axis);
  CHECK(clamp(axis, caors::ivec2{0}, caors::ivec2{3}) == caors::ivec2{3});
  CHECK(lerp(caors::vec2{0}, caors::dvec2{2, 4}, 0.5) == caors::dvec2{1, 2});
}

TEST_CASE("math - GLM preserves the existing TRS transform", "[math][glm]") {
  namespace math = caors::math;
  constexpr float angle = 0.7F;
  const caors::transform local{{3, -5, 7}, glm::angleAxis(angle, caors::vec3{0, 0, 1}), {2, 3, 4}};
  const math::mat4 current = math::to_matrix(local);
  CHECK(current == math::trs(local.translation, local.rotation, local.scale));
  const caors::transform defaults;
  CHECK(defaults.translation == caors::vec3{0});
  CHECK(defaults.rotation == caors::quat{1, 0, 0, 0});
  CHECK(defaults.scale == caors::vec3{1});
  CHECK(math::to_matrix(defaults) == math::mat4{1});
  const glm::mat4 identity{1.0F};
  const auto matrix = glm::translate(identity, glm::vec3{3, -5, 7}) *
                      glm::rotate(identity, angle, glm::vec3{0, 0, 1}) *
                      glm::scale(identity, glm::vec3{2, 3, 4});
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row)
      CHECK(matrix[col][row] == Catch::Approx(current[col][row]).margin(1e-5));
  }
  const auto point = math::transform_point(current, math::vec3{-1, 2, 3});
  const auto projected = matrix * glm::vec4{-1, 2, 3, 1};
  CHECK(projected.x == Catch::Approx(point.x));
  CHECK(projected.y == Catch::Approx(point.y));
  CHECK(projected.z == Catch::Approx(point.z));
  CHECK(projected.w == 1.0F);
}

TEST_CASE("math - GLM projects right-handed near and far planes to zero and one", "[math][glm]") {
  const auto projection = glm::perspective(1.0F, 1.5F, 0.25F, 100.0F);
  const auto near_point = projection * glm::vec4{0, 0, -0.25F, 1};
  const auto far_point = projection * glm::vec4{0, 0, -100, 1};
  CHECK(near_point.z / near_point.w == Catch::Approx(0.0F).margin(1e-6));
  CHECK(far_point.z / far_point.w == Catch::Approx(1.0F));
}

TEST_CASE("非有限矩阵求逆和反投影均清零失败输出", "[math][projection]") {
  using namespace caors::math;
  mat4 invalid{1};
  invalid[0][0] = std::numeric_limits<float>::infinity();
  mat4 inverse{1};
  CHECK_FALSE(try_inverse(invalid, inverse));
  CHECK(inverse == mat4{0});
  vec3 point{1};
  CHECK_FALSE(try_unproject_point(invalid, rect{{0, 0}, {2, 2}}, vec3{2, 1, 1}, point));
  CHECK(point == vec3{0});
}

TEST_CASE("仿射求逆和法线变换支持非均匀缩放、反射和剪切", "[math][transform]") {
  using namespace caors::math;
  mat4 matrix = scaling(vec3{-2, 3, 4});
  matrix[1].x = 1.5F;
  matrix[3] = vec4{4, -8, 3, 1};

  const auto inverse = try_inverse_affine(matrix);
  REQUIRE(inverse);
  CHECK(nearly_equal(matrix * *inverse, mat4{1}));
  CHECK(nearly_equal(*inverse * matrix, mat4{1}));

  const auto normal = try_transform_normal(matrix, vec3{1, 1, 0});
  REQUIRE(normal);
  const vec3 tangent = transform_vector(matrix, vec3{1, -1, 0});
  CHECK(glm::dot(*normal, tangent) == Catch::Approx(0).margin(1e-6));
  CHECK(nearly_equal(*normal, normalized(vec3{-6, 7, 0})));
  matrix[3] = vec4{0, 0, 0, 1};
  CHECK(try_transform_normal(matrix, vec3{1, 1, 0}) == normal);
}

TEST_CASE("仿射求逆和法线变换报告无效输入", "[math][transform]") {
  using namespace caors::math;
  const float infinity = std::numeric_limits<float>::infinity();
  mat4 matrix{1};
  SECTION("零缩放") { matrix[1].y = 0; }
  SECTION("非零但接近平行的基轴") { matrix[1] = vec4{1, 1e-8F, 0, 0}; }
  SECTION("透视投影") { matrix = glm::perspective(1.0F, 1.5F, 0.25F, 100.0F); }
  SECTION("非单位齐次分量") { matrix[3].w = 2; }
  SECTION("非有限线性分量") { matrix[1].x = std::numeric_limits<float>::quiet_NaN(); }
  SECTION("非有限平移") { matrix[3].z = infinity; }
  CHECK_FALSE(try_inverse_affine(matrix));
  CHECK_FALSE(try_transform_normal(matrix, vec3{1, 0, 0}));
  CHECK_FALSE(try_transform_normal(mat4{1}, vec3{0}));
  CHECK_FALSE(try_transform_normal(mat4{1}, vec3{infinity, 1, 0}));
}

TEST_CASE("小尺度可逆且法线与逆平移的表示范围无关", "[math][transform]") {
  using namespace caors::math;
  mat4 matrix = scaling(vec3{1e-20F});
  const auto inverse = try_inverse_affine(matrix);
  REQUIRE(inverse);
  CHECK(nearly_equal(*inverse * matrix, mat4{1}));
  matrix[3].x = std::numeric_limits<float>::max();
  CHECK_FALSE(try_inverse_affine(matrix));
  const auto normal = try_transform_normal(matrix, vec3{1e30F, 0, 0});
  REQUIRE(normal);
  CHECK(*normal == vec3{1, 0, 0});
}

TEST_CASE("TRS 分解按固定符号规则重组非均匀缩放", "[math][transform]") {
  using namespace caors::math;
  const vec3 position{4, -7, 11};
  const quat rotation = glm::angleAxis(2.9F, glm::normalize(vec3{1, -2, 3}));
  for (const float x : {-2.0F, 2.0F}) {
    for (const float y : {-3.0F, 3.0F}) {
      for (const float z : {-5.0F, 5.0F}) {
        CAPTURE(x, y, z);
        const mat4 original = trs(position, rotation, vec3{x, y, z});
        const auto local = try_decompose_trs(original);
        REQUIRE(local);
        CHECK(local->translation == position);
        CHECK(nearly_equal(local->scale, vec3{x * y * z < 0 ? -2 : 2, 3, 5}));
        CHECK(glm::length(local->rotation) == Catch::Approx(1));
        CHECK(nearly_equal(to_matrix(*local), original));
      }
    }
  }
  const auto identity = try_decompose_trs(mat4{1}, 0);
  REQUIRE(identity);
  CHECK(to_matrix(*identity) == mat4{1});
}

TEST_CASE("TRS 分解按单轴尺度判断剪切和舍入误差", "[math][transform]") {
  using namespace caors::math;
  mat4 matrix = scaling(vec3{1e20F, 1e-20F, 1});
  matrix[3].x = 1e30F;
  const auto local = try_decompose_trs(matrix);
  REQUIRE(local);
  CHECK(to_matrix(*local) == matrix);
  matrix[1].x = 1e-24F;
  CHECK_FALSE(try_decompose_trs(matrix));
  const auto approximate = try_decompose_trs(matrix, 1e-3F);
  REQUIRE(approximate);
  const mat4 rebuilt = to_matrix(*approximate);
  for (glm::length_t i = 0; i < 3; ++i) {
    const dvec3 column{matrix[i]};
    CHECK(glm::length(dvec3{rebuilt[i]} - column) <= 1e-3 * glm::length(column));
  }
}

TEST_CASE("TRS 分解拒绝无效矩阵和无效容差", "[math][transform]") {
  using namespace caors::math;
  mat4 matrix{1};
  float tolerance = 1e-5F;
  SECTION("父节点非均匀缩放与子节点旋转产生剪切") {
    matrix = scaling(vec3{2, 1, 1}) * rotation_z(0.7F);
  }
  SECTION("零缩放") { matrix[0] = vec4{0}; }
  SECTION("共线基轴即使容差很大也不能分解") {
    matrix[1] = matrix[0];
    tolerance = 2;
  }
  SECTION("透视分量") { matrix[2].w = 1e-8F; }
  SECTION("非有限平移") { matrix[3].x = std::numeric_limits<float>::infinity(); }
  SECTION("非有限线性分量") { matrix[0].z = std::numeric_limits<float>::quiet_NaN(); }
  SECTION("缩放超过单精度范围") {
    matrix[0].x = matrix[0].y = std::numeric_limits<float>::max();
  }
  SECTION("负容差") { tolerance = -1; }
  SECTION("非有限容差") { tolerance = std::numeric_limits<float>::quiet_NaN(); }
  CHECK_FALSE(try_decompose_trs(matrix, tolerance));
}

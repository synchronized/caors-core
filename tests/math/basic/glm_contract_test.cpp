// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/config.h"
#include "caors/math/functions.h"
#include "caors/math/transform.h"

#include <catch2/catch_all.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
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

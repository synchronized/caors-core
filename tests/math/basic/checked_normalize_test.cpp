// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/quaternion.h"

#include <catch2/catch_all.hpp>
#include <limits>

TEST_CASE("浮点向量和四元数在不同量级下均能归一化", "[math]") {
  using namespace caors::math;
  const auto large = std::numeric_limits<float>::max();
  const auto tiny = std::numeric_limits<float>::min();
  const auto small_direction = try_normalize(vec2{0, -tiny});
  REQUIRE(small_direction);
  CHECK(*small_direction == vec2{0, -1});
  const auto diagonal = try_normalize(vec3{large, 0, -large});
  REQUIRE(diagonal);
  CHECK(nearly_equal(*diagonal, normalized(vec3{1, 0, -1})));
  const auto rotation = try_normalize(dquat{0, 0, -std::numeric_limits<double>::max(), 0});
  REQUIRE(rotation);
  CHECK(*rotation == dquat{0, 0, -1, 0});
  CHECK_FALSE(try_normalize(dvec2{0}));
  CHECK_FALSE(try_normalize(quat{0, 0, 0, 0}));
  CHECK_FALSE(try_normalize(vec4{1, 2, 3, std::numeric_limits<float>::quiet_NaN()}));
  CHECK_FALSE(try_normalize(dquat{std::numeric_limits<double>::infinity(), 1, 2, 3}));
}

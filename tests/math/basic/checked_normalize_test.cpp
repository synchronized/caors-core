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

TEST_CASE("旋转等价按归一化后的最短弦长判定，分量比较仍区分正负", "[math]") {
  using namespace caors::math;
  const dquat q{1, 0, 0, 0};
  CHECK_FALSE(nearly_equal(q, -q));
  CHECK(rotation_equivalent(q, -q, 0.));
  CHECK(rotation_equivalent(q * std::numeric_limits<double>::max(),
                            -q * std::numeric_limits<double>::min()));
  CHECK_FALSE(rotation_equivalent(q, dquat{0, 1, 0, 0}));
  CHECK(rotation_equivalent(q, dquat{1, 0.001, 0, 0}, 0.002));
  CHECK_FALSE(rotation_equivalent(q, dquat{1, 0.001, 0, 0}, 0.0001));
  CHECK_FALSE(rotation_equivalent(q, dquat{0, 0, 0, 0}));
  CHECK_FALSE(rotation_equivalent(q, q, -1.));
  for (auto invalid :
       {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
    CHECK_FALSE(rotation_equivalent(q, q, invalid));
    CHECK_FALSE(rotation_equivalent(dquat{invalid, 0, 0, 0}, q));
  }
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/config.h"
#include "caors/math/transform.h"

#include <catch2/catch_all.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

TEST_CASE("math - GLM preserves the existing TRS transform", "[math][glm]") {
  namespace math = caors::math;
  constexpr float angle = 0.7F;
  const math::mat4 current =
      math::trs({3, -5, 7}, math::quat::from_axis_angle({0, 0, 1}, angle), math::vec3{2, 3, 4});
  const glm::mat4 identity{1.0F};
  const auto matrix = glm::translate(identity, glm::vec3{3, -5, 7}) *
                      glm::rotate(identity, angle, glm::vec3{0, 0, 1}) *
                      glm::scale(identity, glm::vec3{2, 3, 4});
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row)
      CHECK(matrix[col][row] == Catch::Approx(current(row, col)).margin(1e-5));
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

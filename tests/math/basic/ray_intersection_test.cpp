// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/geometry/intersection.h"
#include "caors/math/transform.h"

#include <catch2/catch_all.hpp>

using namespace caors::math;

TEST_CASE("射线与闭包围盒返回最早的非负参数", "[math][ray]") {
  const iaabb box{{-1, -1, -1}, {1, 1, 1}};
  CHECK(intersect(ray{{5, 0, 0}, {-2, 0, 0}}, box).value().t == 2);
  CHECK(intersect(ray{{0, 0, 0}, {2, 0, 0}}, box).value().t == 0);
  CHECK(intersect(ray{{1, 0, 0}, {2, 0, 0}}, box).value().t == 0);
  CHECK(intersect(ray{{-2, 1, 1}, {2, 0, 0}}, box).value().t == 0.5F);
  CHECK(intersect(ray{{0, 0, -2}, {0, 0, 2}}, aabb{}).value().t == 1);
  CHECK_FALSE(intersect(ray{{-2, 2, 0}, {1, 0, 0}}, box));
  CHECK_FALSE(intersect(ray{{-2, 0, 0}, {-1, 0, 0}}, box));
  CHECK_FALSE(intersect(ray{{0, 0, 0}, {0, 0, 0}}, box));
  CHECK_FALSE(intersect(ray{}, aabb::empty()));
}

TEST_CASE("双面三角形接受顶点与共边，排除退化和共面", "[math][ray]") {
  const triangle tri{{0, 0, 2}, {2, 0, 2}, {0, 2, 2}};
  const ray front{{0.5F, 0.5F, 0}, {0, 0, 4}};
  CHECK(intersect(front, tri).value().t == 0.5F);
  CHECK(intersect(front, triangle{tri.c, tri.b, tri.a}).value().t == 0.5F);
  CHECK(intersect(ray{{0.5F, 0.5F, 4}, {0, 0, -1}}, tri).value().t == 2);
  CHECK(intersect(ray{tri.a, {0, 0, 1}}, tri).value().t == 0);
  const ray edge{{1, 1, 0}, {0, 0, 1}};
  CHECK(intersect(edge, tri).value().t == 2);
  CHECK(intersect(edge, triangle{tri.c, tri.b, {2, 2, 2}}).value().t == 2);
  CHECK_FALSE(intersect(ray{{1.5F, 1.5F, 0}, {0, 0, 4}}, tri));
  CHECK_FALSE(intersect(ray{front.origin, -front.direction}, tri));
  CHECK_FALSE(intersect(ray{tri.a, {1, 1, 0}}, tri));
  CHECK_FALSE(intersect(ray{front.origin, {1, 0, 0}}, tri));
  CHECK_FALSE(intersect(front, triangle{tri.a, tri.b, tri.b}));
  CHECK_FALSE(intersect(front, triangle{{0, 0, 2}, {1, 1, 2}, {2, 2, 2}}));
  CHECK_FALSE(intersect(ray{front.origin, vec3{0}}, tri));
}

TEST_CASE("射线参数随几何一起变换时保持不变", "[math][ray]") {
  const ray local{{0.25F, 0.25F, 0}, {0, 0, 2}};
  const triangle tri{{0, 0, 4}, {1, 0, 4}, {0, 1, 4}};
  const aabb bounds{{0, 0, 4}, {1, 1, 5}};
  const mat4 world = translation(vec3{3, -2, 1}) * rotation_y(1.2F) * scaling(vec3{-3, 1, 4});
  const ray transformed{transform_point(world, local.origin), transform_vector(world, local.direction)};
  const triangle surface{transform_point(world, tri.a), transform_point(world, tri.b),
                         transform_point(world, tri.c)};
  const float t = intersect(local, bounds).value().t;
  CHECK(intersect(local, tri).value().t == t);
  const auto hit = intersect(transformed, surface);
  REQUIRE(hit);
  CHECK(hit->t == Catch::Approx(t));
  CHECK(nearly_equal(transformed.origin + hit->t * transformed.direction,
                     transform_point(world, local.origin + t * local.direction)));
}

TEST_CASE("射线求交处理不同尺度和无效数值", "[math][ray]") {
  for (double scale : {1e-180, 1e180}) {
    const dtriangle tri{{0, 0, scale}, {scale, 0, scale}, {0, scale, scale}};
    const dray query{{0.25 * scale, 0.25 * scale, 0}, {0, 0, scale}};
    CHECK(intersect(query, tri).value().t == Catch::Approx(1.0));
  }
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  CHECK_FALSE(intersect(ray{{nan, 0, 0}, {0, 0, 1}}, aabb{}));
  CHECK_FALSE(intersect(ray{}, triangle{{0, 0, 1}, {nan, 1, 1}, {1, 0, 1}}));
  const ray slow{{0, 0, 0}, {0, 0, 1e-30F}};
  CHECK_FALSE(intersect(slow, aabb{{-1, -1, 1e30F}, {1, 1, 1e30F}}));
  CHECK_FALSE(intersect(slow, triangle{{-1, -1, 1e30F}, {1, -1, 1e30F}, {0, 1, 1e30F}}));
}

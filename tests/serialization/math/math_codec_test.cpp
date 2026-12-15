// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_serialization.h"
#include "caors/math.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <catch2/catch_all.hpp>

namespace {
struct math_codec_actor {
  caors::math::vec3 position{0};
  caors::math::quat rotation{1, 0, 0, 0};
  caors::math::rect viewport{};
  caors::math::aabb bounds{};
  caors::math::mat4 transform{0};
  caors::math::ray ray{};
  caors::math::sphere sphere{};
  caors::math::plane plane{};
  caors::math::frustum frustum{};
};

} // namespace

TEST_CASE("摄像机与几何字段通过同一数学记录计划往返", "[serialization][math]") {
  using namespace caors;
  namespace ser = caors::serialization;
  meta::registry_builder types;
  REQUIRE(integration::register_math_records(types).ok());
  REQUIRE(types
              .type<math_codec_actor>(
                  caors::stable_type_id::literal("3fba0310-2f19-4284-b14c-1bcd3f1dfa19"))
              .metadata(ser::record{ser::record_policy::all})
              .property<&math_codec_actor::position>("position")
              .property<&math_codec_actor::rotation>("rotation")
              .property<&math_codec_actor::viewport>("viewport")
              .property<&math_codec_actor::bounds>("bounds")
              .property<&math_codec_actor::transform>("transform")
              .property<&math_codec_actor::ray>("ray")
              .property<&math_codec_actor::sphere>("sphere")
              .property<&math_codec_actor::plane>("plane")
              .property<&math_codec_actor::frustum>("frustum")
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans
              .add_root<math_codec_actor>(ser::plan_operation::capture |
                                          ser::plan_operation::restore_into)
              .ok());
  auto frozen = plans.build().value();
  auto compiled = frozen.find(registry.resolve<math_codec_actor>()).value();
  math_codec_actor actor{};
  actor.position = {1.0F, 2.0F, 3.0F};
  actor.rotation = caors::quat{4, 1, 2, 3};
  actor.viewport = {{10.0F, 20.0F}, {800.0F, 600.0F}};
  actor.bounds = {{-1.0F, -2.0F, -3.0F}, {1.0F, 2.0F, 3.0F}};
  actor.transform = caors::math::mat4{1};
  actor.transform[1][0] = 2.0F;
  actor.transform[3][0] = 7.0F;
  actor.transform[3][2] = -3.0F;
  actor.ray = {{0.0F, 1.0F, 2.0F}, {0.0F, 0.0F, -1.0F}};
  actor.sphere = {{1.0F, 2.0F, 3.0F}, 4.0F};
  actor.plane = {{0.0F, 1.0F, 0.0F}, 0.0F};
  actor.frustum = caors::math::extract_frustum<caors::math::clip_depth::negative_one_to_one>(
      caors::math::mat4{1});

  math_codec_actor decoded{};
  SECTION("JSON") {
    auto json = ser::json::encode(compiled, actor);
    REQUIRE(json);
    REQUIRE(ser::json::restore_into(compiled, decoded, *json));
  }
  SECTION("MessagePack") {
    auto bytes = ser::messagepack::encode(compiled, actor);
    REQUIRE(bytes);
    REQUIRE(ser::messagepack::restore_into(compiled, decoded, bytes->view()));
  }
  CHECK(caors::math::nearly_equal(decoded.position, actor.position));
  CHECK(caors::math::nearly_equal(decoded.rotation, actor.rotation));
  CHECK(caors::math::nearly_equal(decoded.viewport, actor.viewport));
  CHECK(caors::math::nearly_equal(decoded.bounds, actor.bounds));
  CHECK(caors::math::nearly_equal(decoded.transform, actor.transform));
  CHECK(caors::math::nearly_equal(decoded.ray, actor.ray));
  CHECK(caors::math::nearly_equal(decoded.sphere, actor.sphere));
  CHECK(caors::math::nearly_equal(decoded.plane, actor.plane));
  CHECK(caors::math::nearly_equal(decoded.frustum, actor.frustum));
}

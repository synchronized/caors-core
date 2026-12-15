// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/math_meta.h"
#include "caors/meta.h"

#include <catch2/catch_all.hpp>
#include <cstdint>

namespace {
struct game_type {};
template <typename T>
concept accepts_math_registration = requires(caors::meta::registry_builder& builder) {
  caors::integration::register_math_type<T>(builder);
};
} // namespace

template <> struct caors::type_declaration_traits<game_type> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("49b6e949-c0a9-4509-874d-440ca9ce6107"),
      .name = "test.game"};
};

static_assert(accepts_math_registration<caors::math::vec3>);
static_assert(caors::declared_type_name<game_type>() == "test.game");
static_assert(caors::declared_stable_type_id<game_type>());
static_assert(!accepts_math_registration<game_type>);

TEST_CASE("math - meta registration helper registers built in math types", "[math][meta]") {
  caors::meta::registry_builder first, second;
  REQUIRE(caors::integration::register_math_types(first).ok());
  auto registry = first.build().value();
  auto empty = second.build().value();
  CHECK_FALSE(empty.resolve("caors.math.vec3"));
  CHECK_FALSE(registry.resolve("caors.math.dvec3"));
  caors::meta::registry_builder another;
  REQUIRE(caors::integration::register_math_types(another).ok());
  auto other = another.build().value();
  CHECK_FALSE(registry.resolve<glm::vec3>().same_context_type(other.resolve<glm::vec3>()));
  CHECK(registry.resolve<glm::vec3>().same_context_type(registry.resolve(
      caors::stable_type_id{caors::guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56")})));

  const caors::meta::type vec3_type = registry.resolve<caors::math::vec3>();
  REQUIRE(vec3_type);
  constexpr caors::stable_type_id stable{
      caors::guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56")};
  CHECK(vec3_type.same_context_type(registry.resolve(stable)));
  CHECK(other.resolve(stable).same_context_type(other.resolve<glm::vec3>()));
  CHECK_FALSE(vec3_type.same_context_type(other.resolve(stable)));
  CHECK_FALSE(empty.resolve(stable));
  CHECK(vec3_type.name() == "caors.math.vec3");
  CHECK(vec3_type.properties().size() == 3);

  const caors::meta::property x = vec3_type.find_property("x");
  const caors::meta::property y = vec3_type.find_property("y");
  const caors::meta::property z = vec3_type.find_property("z");
  REQUIRE(x);
  REQUIRE(y);
  REQUIRE(z);
  CHECK(x.get_type().name() == "f32");
  CHECK(y.get_type().name() == "f32");
  CHECK(z.get_type().name() == "f32");

  caors::math::vec3 value{1.0F, 2.0F, 3.0F};
  REQUIRE(x.try_get<float>(caors::meta::make_any_ref(vec3_type, value)).has_value());
  CHECK(*x.try_get<float>(caors::meta::make_any_ref(vec3_type, value)) == 1.0F);
  CHECK(x.try_set<float>(caors::meta::make_any_ref(vec3_type, value), 4.0F));
  CHECK(value.x == 4.0F);

  const caors::meta::type quat_type = registry.resolve<caors::math::quat>();
  REQUIRE(quat_type);
  CHECK(quat_type.find_property("w"));

  const auto triangle_type = registry.resolve<caors::math::triangle>();
  REQUIRE(triangle_type);
  CHECK(triangle_type.properties().size() == 3);
  for (auto name : {"a", "b", "c"})
    CHECK(triangle_type.find_property(name).get_type().id() == vec3_type.id());
  CHECK(registry.resolve<glm::mat2>().name() == "caors.math.mat2");

  const auto transform_type = registry.resolve<caors::transform>();
  REQUIRE(transform_type);
  CHECK(transform_type.name() == "caors.math.transform");
  CHECK(transform_type.properties().size() == 3);
  CHECK(transform_type.find_property("translation").get_type().id() == vec3_type.id());
  CHECK(transform_type.find_property("rotation").get_type().id() == quat_type.id());
  CHECK(transform_type.find_property("scale").get_type().id() == vec3_type.id());

  const caors::meta::type rect_type = registry.resolve<caors::math::rect>();
  REQUIRE(rect_type);
  const caors::meta::property position = rect_type.find_property("position");
  REQUIRE(position);
  CHECK(position.get_type().id() == caors::type_id_of<caors::math::vec2>());

  const caors::meta::type aabb_type = registry.resolve<caors::math::aabb>();
  REQUIRE(aabb_type);
  const caors::meta::property minimum = aabb_type.find_property("min");
  REQUIRE(minimum);
  CHECK(minimum.get_type().id() == caors::type_id_of<caors::math::vec3>());

  const caors::meta::type mat4_type = registry.resolve<caors::math::mat4>();
  REQUIRE(mat4_type);
  CHECK(mat4_type.name() == "caors.math.mat4");
  CHECK(mat4_type.find_property("columns"));

  const caors::meta::type ray_type = registry.resolve<caors::math::ray>();
  REQUIRE(ray_type);
  CHECK(ray_type.name() == "caors.math.ray");
  CHECK(ray_type.properties().size() == 2);
  CHECK(ray_type.find_property("origin").get_type().id() == caors::type_id_of<caors::math::vec3>());
  CHECK(ray_type.find_property("direction").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());

  const caors::meta::type sphere_type = registry.resolve<caors::math::sphere>();
  REQUIRE(sphere_type);
  CHECK(sphere_type.find_property("center").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());
  CHECK(sphere_type.find_property("radius").get_type().name() == "f32");

  const caors::meta::type plane_type = registry.resolve<caors::math::plane>();
  REQUIRE(plane_type);
  CHECK(plane_type.find_property("normal").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());
  CHECK(plane_type.find_property("distance").get_type().name() == "f32");

  const caors::meta::type frustum_type = registry.resolve<caors::math::frustum>();
  REQUIRE(frustum_type);
  CHECK(frustum_type.name() == "caors.math.frustum");
  CHECK(frustum_type.properties().size() == 6);
  CHECK(frustum_type.find_property("near").get_type().id() ==
        caors::type_id_of<caors::math::plane>());
}

TEST_CASE("数学类型重复或与已有 GUID 冲突时返回错误", "[math][meta]") {
  caors::meta::registry_builder duplicate;
  REQUIRE(caors::integration::register_math_type<glm::vec3>(duplicate).ok());
  CHECK(caors::integration::register_math_type<caors::vec3>(duplicate).failed());

  struct other_type {};
  caors::meta::registry_builder conflict;
  auto other = conflict.type<other_type>(
      caors::stable_type_id::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"), "other");
  REQUIRE(other.commit().ok());
  CHECK(caors::integration::register_math_types(conflict).failed());
}

TEST_CASE("math - meta registration helper supports scalar template aliases", "[math][meta]") {
  caors::meta::registry_builder builder;
  REQUIRE(caors::integration::register_math_type<caors::math::dvec2>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::ivec3>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::irect>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::dray>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::dsphere>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::dplane>(builder).ok());
  REQUIRE(caors::integration::register_math_type<caors::math::dfrustum>(builder).ok());
  auto registry = builder.build().value();

  const caors::meta::type dvec2_type = registry.resolve<caors::math::dvec2>();
  REQUIRE(dvec2_type);
  CHECK(dvec2_type.name() == "caors.math.dvec2");
  CHECK(dvec2_type.properties().size() == 2);

  const caors::meta::type ivec3_type = registry.resolve<caors::math::ivec3>();
  REQUIRE(ivec3_type);
  CHECK(ivec3_type.name() == "caors.math.ivec3");
  CHECK(ivec3_type.properties().size() == 3);

  const caors::meta::type irect_type = registry.resolve<caors::math::irect>();
  REQUIRE(irect_type);
  CHECK(irect_type.name() == "caors.math.irect");
  CHECK(irect_type.properties().size() == 2);

  const caors::meta::type dray_type = registry.resolve<caors::math::dray>();
  REQUIRE(dray_type);
  CHECK(dray_type.name() == "caors.math.dray");
  CHECK(dray_type.properties().size() == 2);

  const caors::meta::type dsphere_type = registry.resolve<caors::math::dsphere>();
  REQUIRE(dsphere_type);
  CHECK(dsphere_type.name() == "caors.math.dsphere");
  CHECK(dsphere_type.properties().size() == 2);

  const caors::meta::type dplane_type = registry.resolve<caors::math::dplane>();
  REQUIRE(dplane_type);
  CHECK(dplane_type.name() == "caors.math.dplane");
  CHECK(dplane_type.properties().size() == 2);

  const caors::meta::type dfrustum_type = registry.resolve<caors::math::dfrustum>();
  REQUIRE(dfrustum_type);
  CHECK(dfrustum_type.name() == "caors.math.dfrustum");
  CHECK(dfrustum_type.properties().size() == 6);
}

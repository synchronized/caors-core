// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math/registration.h"
#include "caors/meta.h"

#include <catch2/catch_all.hpp>
#include <cstdint>

TEST_CASE("math - meta registration helper registers built in math types", "[math][meta]") {
  REQUIRE(caors::math::register_meta_types().succeeded());
  REQUIRE(caors::math::register_meta_types().succeeded());

  const caors::meta::type vec3_type = caors::meta::find<caors::math::vec3>();
  REQUIRE(vec3_type);
  CHECK(vec3_type.name() == "caors.math.vec3");
  CHECK(vec3_type.properties().size() == 3);

  const caors::meta::property x = vec3_type.find_property("x");
  const caors::meta::property y = vec3_type.find_property("y");
  const caors::meta::property z = vec3_type.find_property("z");
  REQUIRE(x);
  REQUIRE(y);
  REQUIRE(z);
  CHECK(x.get_type().name() == "float");
  CHECK(y.get_type().name() == "float");
  CHECK(z.get_type().name() == "float");

  caors::math::vec3 value{1.0F, 2.0F, 3.0F};
  REQUIRE(x.try_get<float>(caors::meta::make_any_ref(vec3_type, value)).has_value());
  CHECK(*x.try_get<float>(caors::meta::make_any_ref(vec3_type, value)) == 1.0F);
  CHECK(x.try_set<float>(caors::meta::make_any_ref(vec3_type, value), 4.0F));
  CHECK(value.x == 4.0F);

  const caors::meta::type quat_type = caors::meta::find<caors::math::quat>();
  REQUIRE(quat_type);
  CHECK(quat_type.find_property("w"));

  const caors::meta::type rect_type = caors::meta::find<caors::math::rect>();
  REQUIRE(rect_type);
  const caors::meta::property position = rect_type.find_property("position");
  REQUIRE(position);
  CHECK(position.get_type().id() == caors::type_id_of<caors::math::vec2>());

  const caors::meta::type aabb_type = caors::meta::find<caors::math::aabb>();
  REQUIRE(aabb_type);
  const caors::meta::property minimum = aabb_type.find_property("min");
  REQUIRE(minimum);
  CHECK(minimum.get_type().id() == caors::type_id_of<caors::math::vec3>());

  const caors::meta::type mat4_type = caors::meta::find<caors::math::mat4>();
  REQUIRE(mat4_type);
  CHECK(mat4_type.name() == "caors.math.mat4");
  CHECK(mat4_type.properties().size() == 0);

  const caors::meta::type ray_type = caors::meta::find<caors::math::ray>();
  REQUIRE(ray_type);
  CHECK(ray_type.name() == "caors.math.ray");
  CHECK(ray_type.properties().size() == 2);
  CHECK(ray_type.find_property("origin").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());
  CHECK(ray_type.find_property("direction").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());

  const caors::meta::type sphere_type = caors::meta::find<caors::math::sphere>();
  REQUIRE(sphere_type);
  CHECK(sphere_type.find_property("center").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());
  CHECK(sphere_type.find_property("radius").get_type().name() == "float");

  const caors::meta::type plane_type = caors::meta::find<caors::math::plane>();
  REQUIRE(plane_type);
  CHECK(plane_type.find_property("normal").get_type().id() ==
        caors::type_id_of<caors::math::vec3>());
  CHECK(plane_type.find_property("distance").get_type().name() == "float");

  const caors::meta::type frustum_type = caors::meta::find<caors::math::frustum>();
  REQUIRE(frustum_type);
  CHECK(frustum_type.name() == "caors.math.frustum");
  CHECK(frustum_type.properties().size() == 6);
  CHECK(frustum_type.find_property("near").get_type().id() ==
        caors::type_id_of<caors::math::plane>());
}

TEST_CASE("math - meta registration helper supports scalar template aliases", "[math][meta]") {
  REQUIRE(caors::math::register_vec2<double>().succeeded());
  REQUIRE(caors::math::register_vec3<std::int32_t>().succeeded());
  REQUIRE(caors::math::register_rect<std::int32_t>().succeeded());
  REQUIRE(caors::math::register_ray<double>().succeeded());
  REQUIRE(caors::math::register_sphere<double>().succeeded());
  REQUIRE(caors::math::register_plane<double>().succeeded());
  REQUIRE(caors::math::register_frustum<double>().succeeded());

  const caors::meta::type dvec2_type = caors::meta::find<caors::math::dvec2>();
  REQUIRE(dvec2_type);
  CHECK(dvec2_type.name() == "caors.math.dvec2");
  CHECK(dvec2_type.properties().size() == 2);

  const caors::meta::type ivec3_type = caors::meta::find<caors::math::ivec3>();
  REQUIRE(ivec3_type);
  CHECK(ivec3_type.name() == "caors.math.ivec3");
  CHECK(ivec3_type.properties().size() == 3);

  const caors::meta::type irect_type = caors::meta::find<caors::math::irect>();
  REQUIRE(irect_type);
  CHECK(irect_type.name() == "caors.math.irect");
  CHECK(irect_type.properties().size() == 2);

  const caors::meta::type dray_type = caors::meta::find<caors::math::dray>();
  REQUIRE(dray_type);
  CHECK(dray_type.name() == "caors.math.dray");
  CHECK(dray_type.properties().size() == 2);

  const caors::meta::type dsphere_type = caors::meta::find<caors::math::dsphere>();
  REQUIRE(dsphere_type);
  CHECK(dsphere_type.name() == "caors.math.dsphere");
  CHECK(dsphere_type.properties().size() == 2);

  const caors::meta::type dplane_type = caors::meta::find<caors::math::dplane>();
  REQUIRE(dplane_type);
  CHECK(dplane_type.name() == "caors.math.dplane");
  CHECK(dplane_type.properties().size() == 2);

  const caors::meta::type dfrustum_type = caors::meta::find<caors::math::dfrustum>();
  REQUIRE(dfrustum_type);
  CHECK(dfrustum_type.name() == "caors.math.dfrustum");
  CHECK(dfrustum_type.properties().size() == 6);
}

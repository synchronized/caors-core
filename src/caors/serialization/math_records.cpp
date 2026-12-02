// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/math_records.h"

#include "caors/math.h"
#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization {

error register_math_records(meta::registry_builder& builder) {
  using namespace math;
  constexpr record fields{record_policy::all, 1};
  if (auto status =
          builder
              .type<vec2>(guid::literal("f74bb9be-b226-4357-b1d3-2daeef8ea58a"), "caors.math.vec2")
              .metadata(fields)
              .property<&vec2::x>("x")
              .property<&vec2::y>("y")
              .commit())
    return status;
  if (auto status =
          builder
              .type<vec3>(guid::literal("aeade0ca-3df1-4b81-b8d6-85a1f0d92a56"), "caors.math.vec3")
              .metadata(fields)
              .property<&vec3::x>("x")
              .property<&vec3::y>("y")
              .property<&vec3::z>("z")
              .commit())
    return status;
  if (auto status =
          builder
              .type<vec4>(guid::literal("142728e5-6c99-4c85-ae77-3250338aeb58"), "caors.math.vec4")
              .metadata(fields)
              .property<&vec4::x>("x")
              .property<&vec4::y>("y")
              .property<&vec4::z>("z")
              .property<&vec4::w>("w")
              .commit())
    return status;
  if (auto status =
          builder
              .type<quat>(guid::literal("4c7a7131-724f-4e57-bc0c-eccd4f260474"), "caors.math.quat")
              .metadata(fields)
              .property<&quat::x>("x")
              .property<&quat::y>("y")
              .property<&quat::z>("z")
              .property<&quat::w>("w")
              .commit())
    return status;
  if (auto status =
          builder
              .type<mat3>(guid::literal("fe1834de-ed67-4ca6-adca-d4406fcccaba"), "caors.math.mat3")
              .metadata(fields)
              .property<&mat3::columns, &mat3::set_columns>("columns")
              .commit())
    return status;
  if (auto status =
          builder
              .type<mat4>(guid::literal("222dfa86-5e51-437c-be00-cb8560ac6d2a"), "caors.math.mat4")
              .metadata(fields)
              .property<&mat4::columns, &mat4::set_columns>("columns")
              .commit())
    return status;
  if (auto status =
          builder
              .type<rect>(guid::literal("ebefb1ca-d090-4f92-9d01-69e706a54d45"), "caors.math.rect")
              .metadata(fields)
              .property<&rect::position>("position")
              .property<&rect::size>("size")
              .commit())
    return status;
  if (auto status =
          builder
              .type<aabb>(guid::literal("fe37b805-3532-472d-a744-67b90de2b3ce"), "caors.math.aabb")
              .metadata(fields)
              .property<&aabb::min>("min")
              .property<&aabb::max>("max")
              .commit())
    return status;
  if (auto status =
          builder.type<ray>(guid::literal("f72ffc3f-f8a3-4ec2-a850-e9e45c383128"), "caors.math.ray")
              .metadata(fields)
              .property<&ray::origin>("origin")
              .property<&ray::direction>("direction")
              .commit())
    return status;
  if (auto status = builder
                        .type<sphere>(guid::literal("a577200b-10c5-4a71-8fe5-a3bebd21723b"),
                                      "caors.math.sphere")
                        .metadata(fields)
                        .property<&sphere::center>("center")
                        .property<&sphere::radius>("radius")
                        .commit())
    return status;
  if (auto status = builder
                        .type<plane>(guid::literal("93bda6af-cae8-4e35-abe1-0144e715f4b6"),
                                     "caors.math.plane")
                        .metadata(fields)
                        .property<&plane::normal>("normal")
                        .property<&plane::distance>("distance")
                        .commit())
    return status;
  return builder
      .type<frustum>(guid::literal("5b8a516d-88c3-4e70-b74d-99b656158ab0"), "caors.math.frustum")
      .metadata(fields)
      .property<&frustum::left>("left")
      .property<&frustum::right>("right")
      .property<&frustum::bottom>("bottom")
      .property<&frustum::top>("top")
      .property<&frustum::near_plane>("near")
      .property<&frustum::far_plane>("far")
      .commit();
}
} // namespace caors::serialization

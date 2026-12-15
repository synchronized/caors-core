// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "serialization_test_support.h"

namespace caors::tests::serialization {

template <class Actor> auto record_plans(caors::meta::registry_builder& types) {
  namespace ser = caors::serialization;
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<Actor>(ser::plan_operation::capture | ser::plan_operation::restore_into)
              .ok());
  auto plans = builder.build();
  REQUIRE(plans);
  return std::pair{std::move(plans).value(), registry.resolve<Actor>()};
}

template <class Actor, auto Member> auto single_field_plans(caors::guid id, std::string_view name) {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types.type<Actor>(caors::stable_type_id{id})
              .template property<Member>(name)
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  return record_plans<Actor>(types);
}

inline auto actor_plans() {
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<reader_actor>(
                  caors::stable_type_id::literal("1fe2a9ea-734a-40e9-b24f-f07507915faa"))
              .property<&reader_actor::id>("id")
              .property<&reader_actor::active>("active")
              .property<&reader_actor::health>("health")
              .property<&reader_actor::name>("name")
              .metadata(caors::serialization::record{caors::serialization::record_policy::all})
              .commit()
              .ok());
  return record_plans<reader_actor>(types);
}

} // namespace caors::tests::serialization

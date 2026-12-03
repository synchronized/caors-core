// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "serialization_test_support.h"

namespace caors::tests::serialization {

inline auto actor_plans() {
  caors::meta::registry_builder types;
  REQUIRE_FALSE(
      types.type<reader_actor>(caors::guid::literal("1fe2a9ea-734a-40e9-b24f-f07507915faa"))
          .property<&reader_actor::id>("id")
          .property<&reader_actor::active>("active")
          .property<&reader_actor::health>("health")
          .property<&reader_actor::name>("name")
          .metadata(caors::serialization::record{caors::serialization::record_policy::all})
          .commit());
  auto registry = types.build().value();
  caors::serialization::plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<reader_actor>(caors::serialization::plan_operation::capture |
                                             caors::serialization::plan_operation::restore_into));
  return std::pair{plans.build().value(), registry.resolve<reader_actor>()};
}

} // namespace caors::tests::serialization

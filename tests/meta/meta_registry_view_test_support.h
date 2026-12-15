// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/registry_builder.h"
#include "meta_property_test_support.h"

namespace test_meta {

[[nodiscard]] inline caors::error register_registry_actor(caors::meta::registry_builder& registry) {
  return registry
      .type<registry_actor>(caors::stable_type_id{registry_actor_guid},
                            "caors.test.meta.registry_actor")
      .property("id", &registry_actor::id)
      .property("health", &registry_actor::health)
      .commit();
}

[[nodiscard]] inline caors::error register_view_actor(caors::meta::registry_builder& registry) {
  return registry
      .type<view_actor>(caors::stable_type_id{view_actor_guid}, "caors.test.meta.view_actor")
      .property("id", &view_actor::id)
      .property("health", &view_actor::health)
      .commit();
}

} // namespace test_meta

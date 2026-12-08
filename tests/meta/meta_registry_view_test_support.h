// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "meta_property_test_support.h"

namespace test_meta {

[[nodiscard]] inline caors::error register_registry_actor(caors::meta::registry& registry) {
  return caors::meta::registration::type_<registry_actor>(registry, "caors.test.meta.registry_actor")
      .guid(registry_actor_guid)
      .property("id", &registry_actor::id)
      .property("health", &registry_actor::health)
      .commit();
}

[[nodiscard]] inline caors::error register_view_actor(caors::meta::registry& registry) {
  return caors::meta::registration::type_<view_actor>(registry, "caors.test.meta.view_actor")
      .guid(view_actor_guid)
      .property("id", &view_actor::id)
      .property("health", &view_actor::health)
      .commit();
}

} // namespace test_meta

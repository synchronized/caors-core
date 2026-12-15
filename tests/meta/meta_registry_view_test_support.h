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
      .property<&registry_actor::id>("id")
      .property<&registry_actor::health>("health")
      .commit();
}

[[nodiscard]] inline caors::error register_view_actor(caors::meta::registry_builder& registry) {
  return registry
      .type<view_actor>(caors::stable_type_id{view_actor_guid}, "caors.test.meta.view_actor")
      .property<&view_actor::id>("id")
      .property<&view_actor::health>("health")
      .commit();
}

} // namespace test_meta

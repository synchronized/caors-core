// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "meta_test_support.h"

using namespace caors::tests::meta_registry;
TEST_CASE("meta - global registry stores base type information", "[meta]") {
  caors::meta::registry_builder registry_builder;
  CHECK(registry_builder.type<base_actor_type>("caors.test.meta.base_actor").commit() ==
        caors::error{});

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto type = registry.find_type("caors.test.meta.base_actor");
  REQUIRE(type);
  CHECK(type.name() == "caors.test.meta.base_actor");
  const caors::any value = caors::meta::make_any(type);
  REQUIRE(value.valid());
  CHECK(value.size() == sizeof(base_actor_type));
  CHECK(value.alignment() == alignof(base_actor_type));
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/meta/registry_builder.h>
#include <caors/meta/resolve.h>
#include <caors/meta/type.h>
#include <caors/meta/value/any.h>

#include <catch2/catch_all.hpp>

TEST_CASE("headers - meta type query and creation headers expose type facade", "[headers]") {
  caors::meta::registry_builder registry_builder;
  caors::meta::type empty{};
  CHECK_FALSE(empty.valid());

  const caors::meta::type integer = caors::meta::resolve<int>();
  REQUIRE(integer.valid());
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  CHECK_FALSE(registry.find_type<int>().valid());
  CHECK(integer.size() == sizeof(int));
  CHECK(integer.alignment() == alignof(int));

  caors::meta::any value = caors::meta::make_any(integer);
  REQUIRE(value.valid());
  REQUIRE(value.try_cast<const int>() != nullptr);
  CHECK(*value.try_cast<const int>() == 0);
}

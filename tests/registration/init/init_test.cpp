// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/error.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>

namespace {

struct init_actor {};

struct deferred_actor {};

struct late_actor {};
struct enabled {};

caors::error register_deferred_actor(caors::meta::registry& registry) {
  const caors::error status =
      caors::meta::registration::type_<deferred_actor>(registry, "caors.test.init.deferred_actor")
          .commit();
  if (status) {
    return status;
  }
  const caors::meta::type type = registry.find_type<deferred_actor>();
  return type.valid() ? caors::error{} : caors::meta::registration_errc::invalid_type;
}

} // namespace

TEST_CASE("registration - meta registry init runs registrations without becoming read only",
          "[registration]") {
  caors::meta::registry registry;
  REQUIRE(registry.add_registration(register_deferred_actor).succeeded());
  CHECK_FALSE(registry.find_type<deferred_actor>());

  REQUIRE(caors::meta::registration::type_<init_actor>(registry, "caors.test.init.actor").commit() ==
          caors::error{});
  const caors::meta::type type = registry.find_type<init_actor>();
  REQUIRE(type.valid());

  CHECK(registry.init() == caors::error{});
  CHECK(registry.find_type<deferred_actor>().valid());

  caors::meta::registry other;
  CHECK_FALSE(other.find_type<deferred_actor>());
  REQUIRE(other.add_registration(register_deferred_actor).succeeded());
  REQUIRE(other.freeze().succeeded());
  CHECK(other.find_type<deferred_actor>());
  CHECK_FALSE(registry.frozen());

  REQUIRE(caors::meta::registration::type_<late_actor>(registry, "caors.test.init.late")
              .metadata(enabled{})
              .commit() == caors::error{});
  const caors::meta::type late_type = registry.find_type<late_actor>();
  REQUIRE(late_type.valid());
  CHECK(late_type.metadata().find<enabled>());

  CHECK(registry.find_type<late_actor>().id() == late_type.id());
  CHECK(registry.find_type<init_actor>().id() == type.id());
}

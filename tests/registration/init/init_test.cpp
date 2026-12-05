// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta.h"
#include "caors/meta/error.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

namespace {

struct init_actor {};

struct deferred_actor {};

struct late_actor {};
struct enabled {};

caors::error register_deferred_actor(caors::meta::registry& registry) {
  const caors::error status =
      caors::registration::type_<deferred_actor>(registry, "caors.test.init.deferred_actor")
          .commit();
  if (status) {
    return status;
  }
  const caors::meta::type type = caors::meta::find<deferred_actor>(registry);
  return type.valid() ? caors::error{} : caors::meta::registration_errc::invalid_type;
}

} // namespace

TEST_CASE("registration - meta registry init runs registrations without becoming read only",
          "[registration]") {
  caors::meta::registry registry;
  REQUIRE(registry.add_registration(register_deferred_actor).succeeded());
  CHECK_FALSE(caors::meta::find<deferred_actor>(registry));

  REQUIRE(caors::registration::type_<init_actor>(registry, "caors.test.init.actor").commit() ==
          caors::error{});
  const caors::meta::type type = caors::meta::find<init_actor>(registry);
  REQUIRE(type.valid());

  CHECK(registry.init() == caors::error{});
  CHECK(caors::meta::find<deferred_actor>(registry).valid());

  caors::meta::registry other;
  CHECK_FALSE(caors::meta::find<deferred_actor>(other));
  REQUIRE(other.add_registration(register_deferred_actor).succeeded());
  REQUIRE(other.freeze().succeeded());
  CHECK(caors::meta::find<deferred_actor>(other));
  CHECK_FALSE(registry.frozen());

  REQUIRE(caors::registration::type_<late_actor>(registry, "caors.test.init.late")
              .metadata(enabled{})
              .commit() == caors::error{});
  const caors::meta::type late_type = caors::meta::find<late_actor>(registry);
  REQUIRE(late_type.valid());
  CHECK(late_type.metadata().find<enabled>());

  CHECK(caors::meta::find<late_actor>(registry).id() == late_type.id());
  CHECK(caors::meta::find<init_actor>(registry).id() == type.id());
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/meta/capability_facade.h"
#include "caors/meta/error.h"
#include "caors/registration.h"

#include <catch2/catch_all.hpp>

namespace {
struct first_base {
  int prefix = 10;
};
struct actor {
  int health = 8;
};
struct player : first_base, actor {};
}

TEST_CASE("显式注册的普通 C++ 基类可从工厂创建的完整对象调整地址", "[meta][registry]") {
  using namespace caors;
  meta::registry registry;
  meta::context context{registry};
  constexpr auto id = guid::literal("b728d8f3-f03b-4178-a972-adcbc7459350");
  REQUIRE_FALSE(registration::type_<actor>(context, "test.actor").guid(id).commit());
  REQUIRE_FALSE(registration::type_<player>(context, "test.player")
                    .parent<actor>()
                    .meta()
                    .factory()
                    .commit());
  auto type = registry.find_type("test.player");
  REQUIRE(registry.is_a(type.id(), runtime_type_of<actor>()));
  tracking_resource resource{&get_system_memory_resource()};
  {
    auto owner = type.create_owned(meta::construction_source::factory, {}, &resource);
    REQUIRE(owner);
    auto* native = static_cast<player*>(owner.mutable_data());
    auto* adjusted = registry.upcast(type.id(), runtime_type_of<actor>(), native);
    CHECK(adjusted == static_cast<actor*>(native));
    CHECK(resource.statistics().bytes_in_use > 0);
  }
  CHECK(resource.statistics().bytes_in_use == 0);
  CHECK(registration::type_<first_base>(context, "test.unrelated").guid(id).commit() ==
        meta::registration_errc::duplicate_guid);
  CHECK(registry.find_type(type_guid{id}).id() == runtime_type_of<actor>());
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"
#include "caors/memory/tracking.h"
#include "caors/meta/error.h"
#include "caors/meta/registration.h"

#include <catch2/catch_all.hpp>

namespace {
struct first_base {
  int prefix = 10;
};
struct actor {
  int health = 8;
};
struct player : first_base, actor {};
struct virtual_player : virtual actor {};
struct ranked_player : first_base, virtual_player {};

void* create_player(caors::memory::memory_resource* resource) {
  return caors::memory::make<player>(resource);
}

void destroy_player(caors::memory::memory_resource* resource, void* object) noexcept {
  caors::memory::destroy(static_cast<player*>(object), resource);
}
}

TEST_CASE("显式注册的普通 C++ 基类可从工厂创建的完整对象调整地址", "[meta][registry]") {
  using namespace caors;
  meta::registry registry;
  constexpr auto id = guid::literal("b728d8f3-f03b-4178-a972-adcbc7459350");
  REQUIRE_FALSE(meta::registration::type_<actor>(registry, "test.actor").guid(id).commit());
  REQUIRE_FALSE(meta::registration::type_<player>(registry, "test.player")
                    .parent<actor>()
                    .factory(&create_player, &destroy_player)
                    .commit());
  auto type = registry.find_type("test.player");
  REQUIRE(registry.is_a(type.id(), type_id_of<actor>()));
  tracking_resource resource{&caors::memory::default_resource()};
  {
    const auto factory = type.constructions().match(meta::construction_source::factory);
    REQUIRE(factory);
    auto owner = factory.value().invoke(type, {}, &resource).value();
    REQUIRE(owner);
    auto* native = static_cast<player*>(owner.data());
    auto* adjusted = registry.upcast(type.id(), type_id_of<actor>(), native);
    CHECK(adjusted == static_cast<actor*>(native));
    CHECK(resource.statistics().bytes_in_use > 0);
  }
  CHECK(resource.statistics().bytes_in_use == 0);
  CHECK(meta::registration::type_<first_base>(registry, "test.unrelated").guid(id).commit() ==
        meta::registration_errc::duplicate_guid);
  CHECK(registry.find_type(id).id() == type_id_of<actor>());
}

TEST_CASE("只读和可写地址沿同一条登记路径转换到虚基类", "[meta][registry]") {
  using namespace caors;
  meta::registry registry;
  const auto ranked = type_id_of<ranked_player>();
  const auto parent = type_id_of<actor>();
  REQUIRE_FALSE(meta::registration::type_<actor>(registry, "test.actor").commit());
  REQUIRE_FALSE(meta::registration::type_<virtual_player>(registry, "test.virtual_player")
                    .parent<actor>()
                    .commit());
  REQUIRE_FALSE(meta::registration::type_<ranked_player>(registry, "test.ranked_player")
                    .parent<virtual_player>()
                    .commit());
  REQUIRE_FALSE(
      meta::registration::type_<player>(registry, "test.logical_player").parent(parent).commit());

  const bool frozen = GENERATE(false, true);
  CAPTURE(frozen);
  if (frozen)
    REQUIRE_FALSE(registry.freeze());

  ranked_player object;
  player logical;
  auto check = [&](auto* object_address, auto* base_address, auto* logical_address) {
    CHECK(registry.upcast(ranked, parent, object_address) == base_address);
    CHECK(registry.upcast(ranked, ranked, object_address) == object_address);
    CHECK_FALSE(registry.upcast(parent, ranked, base_address));
    CHECK_FALSE(registry.upcast(ranked, type_id_of<first_base>(), object_address));
    CHECK_FALSE(registry.upcast(type_id_of<player>(), parent, logical_address));
    CHECK_FALSE(registry.upcast(ranked, parent, static_cast<decltype(object_address)>(nullptr)));
    CHECK_FALSE(registry.upcast(type_id{}, type_id{}, object_address));
  };
  check(&object, static_cast<actor*>(&object), &logical);
  check(static_cast<const ranked_player*>(&object), static_cast<const actor*>(&object),
        static_cast<const player*>(&logical));
}

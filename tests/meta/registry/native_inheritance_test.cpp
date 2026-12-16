// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"
#include "caors/memory/tracking.h"
#include "caors/meta/detail/type/base_record.h"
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

void* create_player(caors::memory_resource* resource) { return caors::make<player>(resource); }

void destroy_player(caors::memory_resource* resource, void* object) noexcept {
  caors::destroy(static_cast<player*>(object), resource);
}
}

TEST_CASE("基类声明校验区分身份关系、完整转换和不完整转换", "[meta][registry]") {
  using namespace caors;
  using meta::detail::base_record;
  static_assert(static_cast<int>(meta::registration_errc::missing_base) == 15);
  const auto id = type_id_of<actor>();
  const auto cast = meta::detail::base_cast_ops_for<player, actor>();
  const base_record logical{id};
  CHECK(logical.valid());
  CHECK_FALSE(logical.castable());
  const base_record native{id, cast};
  REQUIRE(native.valid());
  CHECK(native.castable());
  CHECK_FALSE(cast.const_upcast(nullptr));
  CHECK_FALSE(cast.mutable_upcast(nullptr));
  for (const auto& invalid :
       {base_record{}, base_record{{}, cast}, base_record{id, {cast.const_upcast, nullptr}},
        base_record{id, {nullptr, cast.mutable_upcast}}}) {
    CHECK_FALSE(invalid.valid());
    CHECK_FALSE(invalid.castable());
  }
}

TEST_CASE("混合继承路径仅沿完整原生分支转换地址", "[meta][registry]") {
  using namespace caors;
  struct logical_root {};
  struct middle : actor {};
  struct leaf : first_base, middle {};
  meta::registry_builder builder;
  REQUIRE(builder.type<logical_root>().commit().ok());
  REQUIRE(builder.type<actor>().base(type_id_of<logical_root>()).commit().ok());
  REQUIRE(builder.type<middle>().base<actor>().commit().ok());
  REQUIRE(builder.type<first_base>().commit().ok());
  REQUIRE(builder.type<leaf>().base(type_id_of<middle>()).base<first_base>().commit().ok());
  auto owner = builder.build().value();
  const auto& registry = *owner;
  const auto id = type_id_of<leaf>();
  leaf object;
  REQUIRE(registry.is_a(id, type_id_of<actor>()));
  REQUIRE(registry.is_a(type_id_of<middle>(), type_id_of<logical_root>()));
  CHECK_FALSE(registry.upcast(id, type_id_of<actor>(), &object));
  CHECK_FALSE(registry.upcast(id, type_id_of<actor>(), static_cast<const leaf*>(&object)));
  CHECK_FALSE(registry.upcast(type_id_of<middle>(), type_id_of<logical_root>(),
                              static_cast<middle*>(&object)));
  CHECK(registry.upcast(id, type_id_of<first_base>(), &object) ==
        static_cast<first_base*>(&object));
  CHECK(registry.upcast(type_id_of<middle>(), type_id_of<actor>(), static_cast<middle*>(&object)) ==
        static_cast<actor*>(&object));
}

TEST_CASE("显式注册的普通 C++ 基类可从工厂创建的完整对象调整地址", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder registry_builder;
  constexpr auto id = guid::literal("b728d8f3-f03b-4178-a972-adcbc7459350");
  REQUIRE(registry_builder.type<actor>(caors::stable_type_id{id}, "test.actor").commit().ok());
  REQUIRE(registry_builder.type<player>("test.player")
              .base<actor>()
              .factory(&create_player, &destroy_player)
              .commit()
              .ok());
  CHECK(registry_builder.type<first_base>(caors::stable_type_id{id}, "test.unrelated").commit() ==
        meta::registration_errc::duplicate_guid);
  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  auto type = registry.find_type("test.player");
  REQUIRE(registry.is_a(type.id(), type_id_of<actor>()));
  tracking_resource resource{&caors::default_resource()};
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
  CHECK(registry.find_type(caors::stable_type_id{id}).id() == type_id_of<actor>());
}

TEST_CASE("只读和可写地址沿同一条登记路径转换到虚基类", "[meta][registry]") {
  using namespace caors;
  meta::registry_builder registry_builder;
  const auto ranked = type_id_of<ranked_player>();
  const auto parent = type_id_of<actor>();
  REQUIRE(registry_builder.type<actor>("test.actor").commit().ok());
  REQUIRE(registry_builder.type<virtual_player>("test.virtual_player").base<actor>().commit().ok());
  REQUIRE(registry_builder.type<ranked_player>("test.ranked_player")
              .base<virtual_player>()
              .commit()
              .ok());
  REQUIRE(registry_builder.type<player>("test.logical_player").base(parent).commit().ok());

  const auto registry_owner = registry_builder.build().value();
  const auto& registry = *registry_owner;
  REQUIRE(registry.frozen());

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

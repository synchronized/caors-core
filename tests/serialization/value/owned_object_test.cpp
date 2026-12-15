// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/owned_object.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <catch2/catch_all.hpp>

namespace {
struct prefix {
  int padding = 1;
};
struct base_part {
  int state = 2;
};
struct player final : prefix, base_part {
  player() { ++live; }
  ~player() { --live; }
  player(const player&) = delete;
  player(player&&) = delete;
  int level() const { return stored; }
  bool set_level(int v) {
    if (v < 0)
      return false;
    stored = v;
    return true;
  }
  int stored = 3;
  inline static int live = 0;
};
struct other : base_part {};
using owner = caors::owned_object<base_part>;
using contract = caors::meta::cap::owned_object;
constexpr auto player_id = caors::guid::literal("e81ee7fd-664b-4cfc-9c22-c069b5aa3c99");
}

TEST_CASE("独占句柄以完整对象地址借用不可移动派生类并原子替换", "[meta][serialization]") {
  using namespace caors;
  using namespace caors::serialization;
  meta::registry_builder builder;
  REQUIRE(builder.type<player>(caors::stable_type_id{player_id})
              .polymorphic_as<base_part>()
              .property<&player::level, &player::set_level>("level")
              .metadata(record{record_policy::all})
              .commit()
              .ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<owner>();
  auto facade = type.capability<contract>();
  REQUIRE(facade);
  CHECK(facade.base_type().same_context_type(registry.resolve<base_part>()));
  REQUIRE(facade.candidates().size() == 1);
  owner source;
  auto host = meta::make_any_ref(type, source);
  auto view = host.capability<contract, meta::cap::access::read_write>();
  REQUIRE(view);
  CHECK_FALSE(view->object());
  REQUIRE(view->emplace(registry.resolve<player>()));
  auto* native = view->object().try_get_mutable<player>();
  REQUIRE(native);
  CHECK(static_cast<void*>(native) != static_cast<void*>(source.get()));
  CHECK(static_cast<base_part*>(native) == source.get());
  const auto readonly = view->as_const().object();
  static_assert(std::same_as<decltype(readonly.data()), const void*>);
  CHECK(readonly.data() == native);
  auto foreign = meta::registry_builder{}.build().value();
  CHECK_FALSE(view->emplace(foreign.resolve<player>()));
  CHECK_FALSE(view->emplace(registry.resolve<other>()));
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto plan = frozen->find(type).value();
  owner target = caors::make_owned_as<base_part, player>();
  auto dest = meta::make_any_ref(type, target);
  auto* original = target.get();
  const auto previous_live = player::live;
  native->stored = -1;
  auto rejected = plan.capture(host);
  REQUIRE(rejected);
  CHECK_FALSE(plan.restore_into(dest, *rejected));
  REQUIRE(target.get() == original);
  CHECK(player::live == previous_live);
  native->stored = 12;
  auto encoded = plan.capture(host);
  REQUIRE(encoded);
  REQUIRE(encoded->as_tagged());
  const auto* tag = std::get_if<caors::global_tag>(&encoded->as_tagged()->tag);
  REQUIRE(tag);
  CHECK(tag->id == player_id);
  REQUIRE(plan.restore_into(dest, *encoded));
  CHECK(target.get() != original);
  auto json = json::encode(plan, host.as_const());
  REQUIRE(json);
  REQUIRE(json::restore_into(plan, dest, *json));
  auto bytes = messagepack::encode(plan, host.as_const());
  REQUIRE(bytes);
  REQUIRE(messagepack::restore_into(plan, dest, bytes->view()));
  CHECK(static_cast<player*>(target.get())->stored == 12);
  CHECK(player::live == previous_live);
  REQUIRE(plan.restore_into(dest, caors::value{}));
  CHECK_FALSE(target);
  auto unauthorized = caors::make_owned_as<base_part, other>();
  CHECK_FALSE(plan.capture(meta::make_any_ref(type, unauthorized)));
}

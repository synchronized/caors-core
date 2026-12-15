// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/core/owned_object.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

namespace {
struct owned_player_record {
  caors::owned_object<polymorphic_value_actor> owner;
};
} // namespace

TEST_CASE("冻结记录按获准派生类型的 GUID 采集并恢复独占字段", "[serialization]") {
  namespace ser = caors::serialization;
  using player = polymorphic_value_player;
  caors::meta::registry_builder types;
  REQUIRE(types.type<player>(caors::stable_type_id{player_guid})
              .polymorphic_as<polymorphic_value_actor>()
              .property<&player::level>("level")
              .property<&player::name>("name")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types
              .type<owned_player_record>(
                  caors::stable_type_id::literal("28e214af-82e0-4885-ad8b-220404bdc431"))
              .property<&owned_player_record::owner>("owner")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [plans, type] = record_plans<owned_player_record>(types);
  const auto plan = plans.find(type).value();
  owned_player_record source{caors::make_owned_as<polymorphic_value_actor, player>()};
  auto* native = static_cast<player*>(source.owner.get());
  native->level = 17;
  native->name = "Ada";
  const auto value = plan.capture(caors::meta::make_any_ref(type, std::as_const(source)));
  REQUIRE(value);
  const auto* owner = value->find_field("owner");
  REQUIRE(owner);
  const auto* tagged = owner->content.as_tagged();
  REQUIRE(tagged);
  const auto* tag = std::get_if<caors::global_tag>(&tagged->tag);
  REQUIRE(tag);
  CHECK(tag->id == player_guid);
  owned_player_record decoded{};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  const auto* restored = dynamic_cast<const player*>(decoded.owner.get());
  REQUIRE(restored);
  CHECK(restored != native);
  CHECK(restored->level == 17);
  CHECK(restored->name == "Ada");
}

namespace {
struct isolated_player : polymorphic_value_actor {
  int score = 0;
};
} // namespace

TEST_CASE("不同注册代独立授权多态候选，拒绝载荷时保留原对象", "[serialization]") {
  namespace ser = caors::serialization;
  using base = polymorphic_value_actor;
  using player = polymorphic_value_player;
  using owner = caors::owned_object<base>;
  caors::meta::registry_builder first, second;
  REQUIRE(first
              .type<isolated_player>(
                  caors::stable_type_id::literal("c1244390-ac7e-4f40-bd43-641a81cc18d6"))
              .polymorphic_as<base>()
              .property<&isolated_player::score>("score")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(second.type<player>(caors::stable_type_id{player_guid})
              .polymorphic_as<base>()
              .property<&player::level>("level")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [first_plans, first_type] = record_plans<owner>(first);
  auto [second_plans, second_type] = record_plans<owner>(second);
  const auto plan = first_plans.find(first_type).value();
  const auto other = second_plans.find(second_type).value();
  auto source = caors::make_owned_as<base, isolated_player>();
  static_cast<isolated_player&>(*source).score = 37;
  auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  owner restored;
  REQUIRE(caors::serialization::json::restore_into(plan, restored, *json));
  auto* actual = dynamic_cast<const isolated_player*>(restored.get());
  REQUIRE(actual);
  CHECK(actual->score == 37);

  auto target = caors::make_owned_as<base, player>();
  auto* original = target.get();
  auto invalid_json = *json;
  auto type_pos = invalid_json.find("c1244390");
  REQUIRE(type_pos != std::string_view::npos);
  invalid_json[type_pos] = 'z';
  auto json_issue = ser::json::restore_into(plan, target, invalid_json);
  REQUIRE_FALSE(json_issue);
  REQUIRE(json_issue.error().offset);
  CHECK(*json_issue.error().offset > 0);
  CHECK(target.get() == original);

  auto bytes = ser::messagepack::encode(plan, source);
  REQUIRE(bytes);
  const auto truncated = bytes->view().first(bytes->view().size() - 1);
  auto pack_issue = ser::messagepack::restore_into(plan, target, truncated);
  REQUIRE_FALSE(pack_issue);
  REQUIRE(pack_issue.error().offset);
  CHECK(*pack_issue.error().offset > 0);
  CHECK(target.get() == original);

  auto value = plan.capture(caors::meta::make_any_ref(first_type, source));
  REQUIRE(value);
  auto rejected = other.restore_into(caors::meta::make_any_ref(second_type, target), *value);
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::invalid_type);
  CHECK(target.get() == original);
  CHECK_FALSE(caors::serialization::json::restore_into(other, target, *json));
  CHECK(target.get() == original);
}

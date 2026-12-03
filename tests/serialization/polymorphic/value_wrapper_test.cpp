// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/core/owned_object.h"
#include "caors/meta/cap/owned_object.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "serialization_polymorphic_value_wrapper_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::polymorphic_value_wrapper;

TEST_CASE("逻辑节点按默认或自定义字段名读取多态封装", "[serialization]") {
  namespace ser = caors::serialization;
  auto parse = [](std::string_view text) { return ser::json::parse(text).value(); };
  const auto standard = parse(R"({"$type":"0fc27d83-344a-4258-909d-f90e5cb72002","$value":29})");
  auto envelope = ser::read_polymorphic_envelope(ser::reader_node{standard});
  REQUIRE(envelope);
  CHECK(envelope->type == player_guid);
  REQUIRE(envelope->payload.get_if<std::uint64_t>());
  CHECK(*envelope->payload.get_if<std::uint64_t>() == 29);

  const auto custom = parse(R"({"kind":"0fc27d83-344a-4258-909d-f90e5cb72002","data":null})");
  auto node = ser::reader_node{custom};
  CHECK(ser::read_polymorphic_envelope(node).error() == ser::errc::not_found);
  auto renamed = ser::read_polymorphic_envelope(node, "kind", "data");
  REQUIRE(renamed);
  CHECK(renamed->type == player_guid);
  CHECK(renamed->payload.kind() == caors::core::value_kind::null);
  for (auto text : {R"({"$type":3,"$value":29})", R"({"$type":"bad","$value":29})",
                    R"({"$type":"00000000-0000-0000-0000-000000000000","$value":29})"}) {
    const auto bad = parse(text);
    CHECK(ser::read_polymorphic_envelope(ser::reader_node{bad}).error() == ser::errc::invalid_type);
  }
}

namespace {
struct owned_player_record {
  caors::core::owned_object<polymorphic_value_actor> owner;
};
} // namespace

TEST_CASE("冻结记录按获准派生类型的 GUID 采集并恢复独占字段", "[serialization]") {
  namespace ser = caors::serialization;
  using player = polymorphic_value_player;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<player>(player_guid.value)
                    .polymorphic_as<polymorphic_value_actor>()
                    .property<&player::level>("level")
                    .property<&player::name>("name")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  REQUIRE_FALSE(
      types.type<owned_player_record>(caors::guid::literal("28e214af-82e0-4885-ad8b-220404bdc431"))
          .property<&owned_player_record::owner>("owner")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto [plans, type] = record_plans<owned_player_record>(types);
  const auto plan = plans.find(type).value();
  owned_player_record source{caors::core::make_owned_as<polymorphic_value_actor, player>()};
  auto* native = static_cast<player*>(source.owner.get());
  native->level = 17;
  native->name = "Ada";
  const auto value = plan.capture(caors::meta::make_any_ref(type, std::as_const(source)));
  REQUIRE(value);
  const auto* owner = value->find_field("owner");
  REQUIRE(owner);
  const auto* tagged = owner->content.as_tagged();
  REQUIRE(tagged);
  const auto* tag = std::get_if<caors::core::global_tag>(&tagged->tag);
  REQUIRE(tag);
  CHECK(tag->id == player_guid.value);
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
  using owner = caors::core::owned_object<base>;
  caors::meta::registry_builder first, second;
  REQUIRE_FALSE(
      first.type<isolated_player>(caors::guid::literal("c1244390-ac7e-4f40-bd43-641a81cc18d6"))
          .polymorphic_as<base>()
          .property<&isolated_player::score>("score")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  REQUIRE_FALSE(second.type<player>(player_guid.value)
                    .polymorphic_as<base>()
                    .property<&player::level>("level")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto [first_plans, first_type] = record_plans<owner>(first);
  auto [second_plans, second_type] = record_plans<owner>(second);
  const auto plan = first_plans.find(first_type).value();
  const auto other = second_plans.find(second_type).value();
  auto source = caors::core::make_owned_as<base, isolated_player>();
  static_cast<isolated_player&>(*source).score = 37;
  auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  owner restored;
  REQUIRE(caors::serialization::json::restore_into(plan, restored, *json));
  auto* actual = dynamic_cast<const isolated_player*>(restored.get());
  REQUIRE(actual);
  CHECK(actual->score == 37);

  auto target = caors::core::make_owned_as<base, player>();
  auto* original = target.get();
  auto value = plan.capture(caors::meta::make_any_ref(first_type, source));
  REQUIRE(value);
  auto rejected = other.restore_into(caors::meta::make_any_ref(second_type, target), *value);
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::invalid_type);
  CHECK(target.get() == original);
  CHECK_FALSE(caors::serialization::json::restore_into(other, target, *json));
  CHECK(target.get() == original);
}

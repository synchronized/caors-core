// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "serialization_test_support.h"
#include "legacy_field_test_support.h"

using namespace caors::tests::serialization;

namespace {
namespace ser = caors::serialization;

struct non_default_slots {
  std::optional<non_default_value> maybe;
  caors::vector<non_default_value> items;
  std::variant<int, non_default_value> choice{0};
};

auto non_default_types(bool bind_constructor) {
  caors::meta::registry_builder types;
  auto item =
      types.type<non_default_value>(caors::guid::literal("60257263-1438-4726-9682-8458a54e67da"));
  item.property<&non_default_value::value>("value");
  if (bind_constructor)
    item.constructor<int>()(ser::constructor_binding{"value"});
  REQUIRE_FALSE(item.metadata(ser::record{ser::record_policy::all}).commit());
  REQUIRE_FALSE(types
                    .type<decltype(non_default_slots::choice)>(
                        caors::guid::literal("76196f2a-6c37-43b0-8d9d-cb7646adc3d5"))
                    .metadata(ser::variant_schema{
                        caors::guid::literal("052134d7-9628-4c25-877b-29595427f689"), {10, 23}})
                    .commit());
  REQUIRE_FALSE(
      types.type<non_default_slots>(caors::guid::literal("81511f54-44af-4467-8392-5e4dd8cc2240"))
          .property<&non_default_slots::maybe>("maybe")
          .property<&non_default_slots::items>("items")
          .property<&non_default_slots::choice>("choice")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  REQUIRE_FALSE(types
                    .type<non_default_field_actor>(
                        caors::guid::literal("1e59114a-e37b-419c-994a-192eae04d959"))
                    .property<&non_default_field_actor::value>("value")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  return types.build().value();
}

TEST_CASE("冻结时按操作区分原地更新与新建非默认构造的载荷", "[serialization]") {
  auto registry = non_default_types(false);
  for (auto type : {registry.resolve<decltype(non_default_slots::maybe)>(),
                    registry.resolve<decltype(non_default_slots::items)>(),
                    registry.resolve<decltype(non_default_slots::choice)>()}) {
    ser::plan_set_builder builder{registry};
    REQUIRE_FALSE(builder.add_root(type, ser::plan_operation::restore_into));
    const auto rejected = builder.build();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
  }

  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<non_default_field_actor>(ser::plan_operation::restore_into |
                                                          ser::plan_operation::capture));
  const auto plans = builder.build().value();
  const auto plan = plans.find(registry.resolve<non_default_field_actor>()).value();
  non_default_field_actor actor{non_default_value{1}};
  auto text = caors::to_json(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"value":{"value":1}})");
  REQUIRE(caors::read_json_from(plan, actor, R"({"value":{"value":7}})"));
  CHECK(actor.value.value == 7);
}

TEST_CASE("可选值、序列及分支通过冻结的构造参数创建载荷", "[serialization]") {
  auto registry = non_default_types(true);
  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<non_default_slots>(ser::plan_operation::restore_into |
                                                    ser::plan_operation::capture));
  const auto plans = builder.build().value();
  const auto plan = plans.find(registry.resolve<non_default_slots>()).value();
  non_default_slots target;
  REQUIRE(caors::read_json_from(
      plan, target,
      R"({"maybe":{"value":5},"items":[{"value":6}],"choice":{"$case":23,"$value":{"value":7}}})"));
  REQUIRE(target.maybe);
  CHECK(target.maybe->value == 5);
  REQUIRE(target.items.size() == 1);
  CHECK(target.items.front().value == 6);
  REQUIRE(target.choice.index() == 1);
  CHECK(std::get<1>(target.choice).value == 7);

  for (auto bad : {R"({"maybe":{}})", R"({"items":[{"value":8},{}]})",
                   R"({"choice":{"$case":23,"$value":{}}})"}) {
    CHECK_FALSE(caors::read_json_from(plan, target, bad));
    REQUIRE(target.maybe);
    CHECK(target.maybe->value == 5);
    REQUIRE(target.items.size() == 1);
    CHECK(target.items.front().value == 6);
    REQUIRE(target.choice.index() == 1);
    CHECK(std::get<1>(target.choice).value == 7);
  }
  REQUIRE(caors::read_json_from(
      plan, target, R"({"maybe":null,"items":[],"choice":{"$case":23,"$value":{"value":9}}})"));
  CHECK_FALSE(target.maybe);
  CHECK(target.items.empty());
  CHECK(std::get<1>(target.choice).value == 9);
}
} // namespace

TEST_CASE("serialization - rejects empty non default constructible unique pointers",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_type);
  CHECK(actor.value == nullptr);
}

TEST_CASE("serialization - constructs empty non default unique pointers with context strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};
  caors::serialization::context context = non_default_construction_context();

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.value != nullptr);
  CHECK(actor.value->value == 7);
}

TEST_CASE("serialization - destroys constructed values when wrapper takeover fails",
          "[serialization]") {
  require_failing_takeover_actor_metadata();
  takeover_rollback_value::reset_counts();

  failing_takeover_actor actor{};
  caors::serialization::context context = takeover_rollback_construction_context();

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_field);
  CHECK(actor.value.value == nullptr);
  CHECK(takeover_rollback_value::constructed_count == 1);
  CHECK(takeover_rollback_value::destroyed_count == 1);
}

TEST_CASE("serialization - updates existing non default constructible unique pointers",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};
  actor.value = std::make_unique<non_default_value>(1);

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.value != nullptr);
  CHECK(actor.value->value == 7);
}

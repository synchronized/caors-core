// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json.h"
#include "serialization_test_support.h"

using namespace caors::tests::serialization;

namespace {
namespace ser = caors::serialization;

struct non_default_value {
  explicit non_default_value(int value) : value(value) {}

  int value = 0;
};

struct non_default_field_actor {
  non_default_value value{1};
};

struct non_default_slots {
  std::optional<non_default_value> maybe;
  caors::vector<non_default_value> items;
  std::variant<int, non_default_value> choice{0};
};

auto non_default_types(bool bind_constructor) {
  caors::meta::registry_builder types;
  auto item = types.type<non_default_value>(
      caors::stable_type_id::literal("60257263-1438-4726-9682-8458a54e67da"));
  item.property<&non_default_value::value>("value");
  if (bind_constructor)
    item.constructor<int>()(ser::constructor_binding{"value"});
  REQUIRE(item.metadata(ser::record{ser::record_policy::all}).commit().ok());
  REQUIRE(types
              .type<decltype(non_default_slots::choice)>(
                  caors::stable_type_id::literal("76196f2a-6c37-43b0-8d9d-cb7646adc3d5"))
              .metadata(ser::variant_schema{
                  caors::guid::literal("052134d7-9628-4c25-877b-29595427f689"), {10, 23}})
              .commit()
              .ok());
  REQUIRE(types
              .type<non_default_slots>(
                  caors::stable_type_id::literal("81511f54-44af-4467-8392-5e4dd8cc2240"))
              .property<&non_default_slots::maybe>("maybe")
              .property<&non_default_slots::items>("items")
              .property<&non_default_slots::choice>("choice")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types
              .type<non_default_field_actor>(
                  caors::stable_type_id::literal("1e59114a-e37b-419c-994a-192eae04d959"))
              .property<&non_default_field_actor::value>("value")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  return types.build().value();
}

TEST_CASE("冻结时按操作区分原地更新与新建非默认构造的载荷", "[serialization]") {
  auto registry = non_default_types(false);
  for (auto type : {registry.resolve<decltype(non_default_slots::maybe)>(),
                    registry.resolve<decltype(non_default_slots::items)>(),
                    registry.resolve<decltype(non_default_slots::choice)>()}) {
    ser::plan_set_builder builder{registry};
    REQUIRE(builder.add_root(type, ser::plan_operation::restore_into).ok());
    const auto rejected = builder.build();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
  }

  ser::plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root<non_default_field_actor>(ser::plan_operation::restore_into |
                                                 ser::plan_operation::capture)
              .ok());
  const auto plans = builder.build().value();
  const auto plan = plans.find(registry.resolve<non_default_field_actor>()).value();
  non_default_field_actor actor{non_default_value{1}};
  auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"value":{"value":1}})");
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"value":{"value":7}})"));
  CHECK(actor.value.value == 7);
}

TEST_CASE("可选值、序列及分支通过冻结的构造参数创建载荷", "[serialization]") {
  auto registry = non_default_types(true);
  ser::plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root<non_default_slots>(ser::plan_operation::restore_into |
                                           ser::plan_operation::capture)
              .ok());
  const auto plans = builder.build().value();
  const auto plan = plans.find(registry.resolve<non_default_slots>()).value();
  non_default_slots target;
  REQUIRE(caors::serialization::json::restore_into(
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
    CHECK_FALSE(caors::serialization::json::restore_into(plan, target, bad));
    REQUIRE(target.maybe);
    CHECK(target.maybe->value == 5);
    REQUIRE(target.items.size() == 1);
    CHECK(target.items.front().value == 6);
    REQUIRE(target.choice.index() == 1);
    CHECK(std::get<1>(target.choice).value == 7);
  }
  REQUIRE(caors::serialization::json::restore_into(
      plan, target, R"({"maybe":null,"items":[],"choice":{"$case":23,"$value":{"value":9}}})"));
  CHECK_FALSE(target.maybe);
  CHECK(target.items.empty());
  CHECK(std::get<1>(target.choice).value == 9);
}

struct tracked_value {
  explicit tracked_value(int n) : value(n) { ++created; }
  tracked_value(const tracked_value&) = delete;
  tracked_value& operator=(const tracked_value&) = delete;
  ~tracked_value() { ++destroyed; }

  int value;
  static inline int created = 0;
  static inline int destroyed = 0;
};

using owner = std::unique_ptr<tracked_value>;

struct owner_factory {
  static constexpr bool nullable = false;
  static ser::data_schema schema() {
    const std::array<ser::schema_node, 2> nodes{ser::schema_record{{}, 0, {{"value", 1, true}}},
                                                caors::value_kind::int64};
    return ser::data_schema::build(nodes).value();
  }
  static caors::result<owner> construct(ser::reader_node input) {
    const auto field = input.find("value");
    const auto* number = field ? field->get_if<std::int64_t>() : nullptr;
    if (!number || !std::in_range<int>(*number) || *number < 0)
      return caors::unexpected{caors::error{ser::errc::invalid_argument}};
    return std::make_unique<tracked_value>(static_cast<int>(*number));
  }
};

struct owner_field {
  owner installed;
  bool accept = true;
  int attempts = 0;

  bool set(owner&& candidate) {
    ++attempts;
    if (!accept)
      return false;
    installed = std::move(candidate);
    return true;
  }
};

void register_owner_field(caors::meta::registry_builder& types) {
  REQUIRE(
      types
          .type<owner_field>(caors::stable_type_id::literal("57f820fb-8669-45f4-bfbe-81dd548cbe31"))
          .property<nullptr, &owner_field::set>("item")(ser::field{})
          .metadata(ser::record{})
          .commit()
          .ok());
}

TEST_CASE("非默认构造的独占字段缺少持久化策略时在冻结阶段报告字段名", "[serialization]") {
  caors::meta::registry_builder types;
  register_owner_field(types);
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<owner_field>(ser::plan_operation::restore_into).ok());
  const auto rejected = builder.build();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::unsupported);
  CHECK(rejected.error().path == caors::vector<caors::string>{"item"});
}

TEST_CASE("非默认构造的独占字段通过显式工厂恢复，失败时只释放候选", "[serialization]") {
  caors::meta::registry_builder types;
  register_owner_field(types);

  REQUIRE(types.type<owner>(caors::stable_type_id::literal("f29383ec-b27d-4654-b723-a579bb2c24f5"))
              .capability(ser::cap::codec::of<owner, owner_factory>())
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<owner_field>(ser::plan_operation::restore_into).ok());
  const auto plans = builder.build().value();
  const auto plan = plans.find(registry.resolve<owner_field>()).value();
  const int created = tracked_value::created;
  const int destroyed = tracked_value::destroyed;
  owner_field target;
  SECTION("从空字段创建对象，替换已有对象") {
    REQUIRE(caors::serialization::json::restore_into(plan, target, R"({"item":{"value":7}})"));
    REQUIRE(target.installed);
    CHECK(target.installed->value == 7);
    REQUIRE(caors::serialization::json::restore_into(plan, target, R"({"item":{"value":9}})"));
    REQUIRE(target.installed);
    CHECK(target.installed->value == 9);
    CHECK(target.attempts == 2);
    CHECK(tracked_value::created == created + 2);
    CHECK(tracked_value::destroyed == destroyed + 1);
  }
  SECTION("工厂返回错误时不调用 setter") {
    const auto status =
        caors::serialization::json::restore_into(plan, target, R"({"item":{"value":-1}})");
    REQUIRE_FALSE(status);
    CHECK(status.error().cause == ser::errc::invalid_argument);
    CHECK(status.error().path == caors::vector<caors::string>{"item"});
    CHECK_FALSE(target.installed);
    CHECK(target.attempts == 0);
    CHECK(tracked_value::created == created);
    CHECK(tracked_value::destroyed == destroyed);
  }
  SECTION("setter 拒绝候选时原对象保留，候选恰好析构一次") {
    target.installed = std::make_unique<tracked_value>(1);
    const auto* original = target.installed.get();
    target.accept = false;
    const auto status =
        caors::serialization::json::restore_into(plan, target, R"({"item":{"value":7}})");
    REQUIRE_FALSE(status);
    CHECK(status.error().cause == ser::errc::invalid_field);
    CHECK(status.error().path == caors::vector<caors::string>{"item"});
    REQUIRE(target.installed.get() == original);
    CHECK(target.installed->value == 1);
    CHECK(target.attempts == 1);
    CHECK(tracked_value::created == created + 2);
    CHECK(tracked_value::destroyed == destroyed + 1);
  }
}
} // namespace

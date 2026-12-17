// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/serialization/cap/codec/stable_type_id.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <cstdint>
#include <map>
#include <set>

using namespace caors::tests::serialization;

namespace {

auto guid_actor_plans() {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<codec_guid_actor>(
                  caors::stable_type_id::literal("ec84573f-7cec-450b-af6f-747aed014cd7"))
              .property<&codec_guid_actor::id>("id")
              .property<&codec_guid_actor::type>("type")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  return record_plans<codec_guid_actor>(types);
}

} // namespace

TEST_CASE("GUID 可以直接作为冻结计划的根", "[serialization][plan-io]") {
  constexpr auto id = caors::guid::literal("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  caors::meta::registry_builder types;
  auto [plans, type] = record_plans<caors::guid>(types);
  const auto plan = plans.find(type).value();
  const auto captured = plan.capture(caors::meta::make_any_ref(type, id));
  REQUIRE(captured);
  CHECK(*captured == caors::value{id});
  caors::guid target{};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, target), *captured));
  CHECK(target == id);
}

TEST_CASE("冻结计划按 GUID 读写普通标识和类型标识", "[serialization][plan-io]") {
  auto [plans, type] = guid_actor_plans();
  const auto plan = plans.find(type).value();
  const codec_guid_actor source{caors::guid::literal("2f6d1f64-7a3a-4db2-9a2d-123456789abc"),
                                caors::guid::literal("5ed39a97-7b20-4d87-86ac-e62a4a615b10")};
  auto value = plan.capture(caors::meta::make_any_ref(type, source));
  REQUIRE(value);
  REQUIRE(value->find_field("type"));
  CHECK(value->find_field("type")->content == caors::value{source.type});

  auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  CHECK(
      *json ==
      R"({"id":"2f6d1f64-7a3a-4db2-9a2d-123456789abc","type":"5ed39a97-7b20-4d87-86ac-e62a4a615b10"})");
  codec_guid_actor target{};
  REQUIRE(caors::serialization::json::restore_into(plan, target, *json));
  CHECK(target.id == source.id);
  CHECK(target.type == source.type);

  auto bad = caors::serialization::json::restore_into(
      plan, target, R"({"id":"00000000-0000-0000-0000-000000000000","type":"invalid-guid"})");
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == caors::serialization::errc::invalid_argument);
  CHECK(bad.error().path == caors::vector<caors::string>{"type"});
  CHECK(target.id == source.id);
  CHECK(target.type == source.type);

  auto bytes = caors::serialization::messagepack::encode(plan, source);
  REQUIRE(bytes);
  codec_guid_actor binary{};
  REQUIRE(caors::serialization::messagepack::restore_into(plan, binary, *bytes));
  CHECK(binary.id == source.id);
  CHECK(binary.type == source.type);
}

TEST_CASE("类型标识可作为冻结映射的键并保留空 GUID", "[serialization][plan-io]") {
  using mapping = std::map<caors::guid, int>;
  caors::meta::registry_builder types;
  auto [plans, type] = record_plans<mapping>(types);
  const auto plan = plans.find(type).value();
  const mapping source{{caors::guid::nil(), 3},
                       {caors::guid::literal("dba42bc9-a50d-425b-ae54-e34edeeabd64"), 7}};
  const auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  CHECK(*json ==
        R"({"00000000-0000-0000-0000-000000000000":3,"dba42bc9-a50d-425b-ae54-e34edeeabd64":7})");
  mapping target;
  REQUIRE(caors::serialization::json::restore_into(plan, target, *json));
  CHECK(target == source);
}

namespace {
struct persistent_actor {};
struct competing_actor {};
using persistent_id = caors::stable_type_id;
constexpr auto actor_guid = caors::guid::literal("78618fa3-3339-46df-a002-93245574c021");
static_assert(sizeof(persistent_id) == sizeof(caors::guid));
static_assert(alignof(persistent_id) == alignof(caors::guid));
static_assert(std::is_trivially_copyable_v<persistent_id>);
static_assert(!std::is_convertible_v<caors::guid, persistent_id>);
static_assert(!std::is_convertible_v<persistent_id, caors::guid>);
}
template <> struct caors::type_declaration_traits<persistent_actor> {
  static constexpr caors::type_declaration value{.stable_id = persistent_id{actor_guid}};
};

TEST_CASE("持久类型身份沿用声明值，改名后在新注册代重新绑定", "[serialization][stable]") {
  using namespace caors::meta;
  constexpr auto id = caors::declared_stable_type_id<const persistent_actor&>();
  static_assert(id.value() == actor_guid);
  static_assert(!caors::declared_stable_type_id<competing_actor>());
  static_assert(id > persistent_id{});
  CHECK(std::hash<persistent_id>{}(id) == caors::guid_hash{}(actor_guid));
  registry_builder first, second, conflict;
  REQUIRE(first.type<persistent_actor>(id, "previous").commit().ok());
  REQUIRE(second.type<persistent_actor>(id, "current").commit().ok());
  auto old = first.build().value();
  auto current = second.build().value();
  auto original = old.resolve(id);
  REQUIRE(original);
  CHECK_FALSE(current.owns(original));
  CHECK_FALSE(current.resolve(persistent_id{}));
  auto rebound = current.resolve(original.stable_id());
  REQUIRE(rebound);
  CHECK(current.owns(rebound));
  CHECK(rebound.stable_id() == id);
  CHECK(rebound.name() != original.name());
  REQUIRE(conflict.type<persistent_actor>(id).commit().ok());
  CHECK(conflict.type<competing_actor>(id).commit() == registration_errc::duplicate_guid);
}

TEST_CASE("持久身份 Codec 使用原 GUID 标量且失败保留目标", "[serialization][stable]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(
      types.extend<persistent_id>().capability(ser::cap::codec::of<persistent_id>()).commit().ok());
  auto [plans, type] = record_plans<persistent_id>(types);
  const auto plan = plans.find(type).value();
  for (auto id : {persistent_id{actor_guid}, persistent_id{}}) {
    auto captured = plan.capture(caors::meta::make_any_ref(type, id));
    REQUIRE(captured);
    CHECK(*captured == caors::value{id.value()});
    auto text = ser::json::encode(plan, id);
    REQUIRE(text);
    auto binary = ser::messagepack::encode(plan, id);
    REQUIRE(binary);
    persistent_id target;
    REQUIRE(ser::json::restore_into(plan, target, *text));
    CHECK(target == id);
    target = persistent_id{actor_guid};
    REQUIRE(ser::messagepack::restore_into(plan, target, *binary));
    CHECK(target == id);
    CHECK_FALSE(ser::json::restore_into(plan, target, "42"));
    CHECK(target == id);
  }
}

TEST_CASE("定宽整数的持久身份不改变数值载荷和导出 Schema", "[serialization][stable]") {
  namespace ser = caors::serialization;
  using number = std::int32_t;
  caors::meta::registry_builder types;
  REQUIRE(types.type<number>().commit().ok());
  auto [plans, type] = record_plans<number>(types);
  REQUIRE(type.stable_id() == caors::declared_stable_type_id<number>());
  const auto plan = plans.find(type).value();
  const auto schema = plan.export_schema();
  REQUIRE(schema);
  CHECK(schema->validate(caors::value{42}));
  CHECK_FALSE(schema->validate(caors::value{type.stable_id().value()}));

  constexpr number source = 42;
  const auto text = ser::json::encode(plan, source);
  REQUIRE(text);
  CHECK(*text == "42");
  const auto binary = ser::messagepack::encode(plan, source);
  REQUIRE(binary);
  REQUIRE(binary->size() == 1);
  CHECK(static_cast<unsigned>((*binary)[0]) == 0x2aU);
  number target{};
  REQUIRE(ser::json::restore_into(plan, target, "42"));
  CHECK(target == source);
  target = 0;
  REQUIRE(ser::messagepack::restore_into(plan, target, *binary));
  CHECK(target == source);
}

TEST_CASE("持久类型身份按 Codec 的 GUID 表示用作映射键", "[serialization][stable]") {
  namespace ser = caors::serialization;
  using mapping = std::map<persistent_id, int>;
  caors::meta::registry_builder types;
  REQUIRE(
      types.extend<persistent_id>().capability(ser::cap::codec::of<persistent_id>()).commit().ok());
  auto [plans, type] = record_plans<mapping>(types);
  const auto plan = plans.find(type).value();
  const mapping source{{persistent_id{actor_guid}, 7}};
  const auto json = ser::json::encode(plan, source);
  REQUIRE(json);
  CHECK(*json == R"({"78618fa3-3339-46df-a002-93245574c021":7})");
  mapping target;
  REQUIRE(ser::json::restore_into(plan, target, *json));
  CHECK(target == source);
  target.clear();
  REQUIRE(ser::json::restore_into(plan, target, R"([["78618fa3-3339-46df-a002-93245574c021",7]])"));
  CHECK(target == source);
  CHECK_FALSE(ser::json::restore_into(plan, target, R"({"bad":1})"));
  CHECK_FALSE(ser::json::restore_into(
      plan, target,
      R"({"78618fa3-3339-46df-a002-93245574c021":1,"78618fa3-3339-46df-a002-93245574c021":2})"));
  CHECK(target == source);
  const auto bytes = ser::messagepack::encode(plan, source);
  REQUIRE(bytes);
  target.clear();
  REQUIRE(ser::messagepack::restore_into(plan, target, *bytes));
  CHECK(target == source);
}

namespace {
template <class T> struct wrapped_id {
  T value{};
  auto operator<=>(const wrapped_id&) const = default;
};
} // namespace

TEST_CASE("强类型 GUID 集合按数组往返，重复元素不替换目标", "[serialization][codec]") {
  namespace ser = caors::serialization;
  using id = wrapped_id<caors::guid>;
  using collection = std::set<id>;
  caors::meta::registry_builder types;
  REQUIRE(types.extend<id>().capability(ser::cap::codec::member<&id::value>()).commit().ok());
  auto [plans, type] = record_plans<collection>(types);
  const auto plan = plans.find(type).value();
  const collection source{id{actor_guid}};
  const auto text = ser::json::encode(plan, source);
  REQUIRE(text);
  CHECK(*text == R"(["78618fa3-3339-46df-a002-93245574c021"])");
  collection target;
  REQUIRE(ser::json::restore_into(plan, target, *text));
  CHECK(target == source);
  CHECK_FALSE(ser::json::restore_into(
      plan, target,
      R"(["00000000-0000-0000-0000-000000000000","00000000-0000-0000-0000-000000000000"])"));
  CHECK(target == source);
  const auto binary = ser::messagepack::encode(plan, source);
  REQUIRE(binary);
  target.clear();
  REQUIRE(ser::messagepack::restore_into(plan, target, *binary));
  CHECK(target == source);
}

TEST_CASE("显式成员 Codec 可构造强类型键，整数越界不替换原容器", "[serialization][codec]") {
  namespace ser = caors::serialization;
  using entity_id = wrapped_id<std::uint16_t>;
  using asset_id = wrapped_id<caors::guid>;
  using mapping = std::map<entity_id, std::map<asset_id, int>>;
  caors::meta::registry_builder types;
  REQUIRE(types.extend<entity_id>()
              .capability(ser::cap::codec::member<&entity_id::value>())
              .commit()
              .ok());
  REQUIRE(types.extend<asset_id>()
              .capability(ser::cap::codec::member<&asset_id::value>())
              .commit()
              .ok());
  auto [plans, type] = record_plans<mapping>(types);
  const auto plan = plans.find(type).value();
  const mapping source{{entity_id{65535}, {{asset_id{actor_guid}, 7}}}};
  const auto text = ser::json::encode(plan, source);
  REQUIRE(text);
  CHECK(*text == R"({"65535":{"78618fa3-3339-46df-a002-93245574c021":7}})");
  mapping target;
  REQUIRE(ser::json::restore_into(plan, target, *text));
  CHECK(target == source);
  CHECK_FALSE(ser::json::restore_into(plan, target, R"({"65536":{}})"));
  CHECK(target == source);
  const auto binary = ser::messagepack::encode(plan, source);
  REQUIRE(binary);
  target.clear();
  REQUIRE(ser::messagepack::restore_into(plan, target, *binary));
  CHECK(target == source);
}

TEST_CASE("有符号成员 Codec 保留符号并拒绝越界原位恢复", "[serialization][codec]") {
  namespace ser = caors::serialization;
  using id = wrapped_id<std::int8_t>;
  caors::meta::registry_builder types;
  REQUIRE(types.extend<id>().capability(ser::cap::codec::member<&id::value>()).commit().ok());
  auto [plans, type] = record_plans<id>(types);
  const auto plan = plans.find(type).value();
  id target{};
  REQUIRE(ser::json::restore_into(plan, target, "-128"));
  CHECK(ser::json::encode(plan, target).value() == "-128");
  CHECK_FALSE(ser::json::restore_into(plan, target, "128"));
  CHECK_FALSE(ser::json::restore_into(plan, target, "-129"));
  CHECK(target.value == -128);
}

TEST_CASE("映射键按 Codec 的逻辑契约及操作方向检查资格", "[serialization][codec]") {
  namespace ser = caors::serialization;
  using id = wrapped_id<std::uint32_t>;
  using mapping = std::map<id, int>;
  auto binding = ser::cap::codec::member<&id::value>();
  const auto supports = [&](ser::plan_operation operation) {
    caors::meta::registry_builder types;
    REQUIRE(types.extend<id>().capability(binding).commit().ok());
    auto registry = types.build().value();
    ser::plan_set_builder builder{registry};
    REQUIRE(builder.add_root<mapping>(operation).ok());
    return bool(builder.build());
  };
  binding.ops.construct = nullptr;
  CHECK(supports(ser::plan_operation::capture));
  CHECK_FALSE(supports(ser::plan_operation::restore_into));
  binding.data.schema.reset();
  CHECK_FALSE(supports(ser::plan_operation::capture));
  binding.data.schema =
      ser::data_schema::build(std::array<ser::schema_node, 1>{caors::value_kind::boolean}).value();
  CHECK_FALSE(supports(ser::plan_operation::capture));
}

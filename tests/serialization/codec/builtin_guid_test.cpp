// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_builtin_guid_codec_built_in_codecs_deserialize_guid_and_type_guid_from_strings_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"

#include <map>

using namespace caors::tests::serialization;

namespace {

auto guid_actor_plans() {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(
      types.type<codec_guid_actor>(caors::guid::literal("ec84573f-7cec-450b-af6f-747aed014cd7"))
          .property<&codec_guid_actor::id>("id")
          .property<&codec_guid_actor::type>("type")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  return record_plans<codec_guid_actor>(types);
}

} // namespace

TEST_CASE("GUID 和类型 GUID 可以直接作为冻结计划的根", "[serialization][plan-io]") {
  constexpr auto id = caors::guid::literal("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  const auto check_root = [id]<class T>(const T& source) {
    caors::meta::registry_builder types;
    auto [plans, type] = record_plans<T>(types);
    const auto plan = plans.find(type).value();
    const auto captured = plan.capture(caors::meta::make_any_ref(type, source));
    REQUIRE(captured);
    CHECK(*captured == caors::core::value{id});
    T target{};
    REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, target), *captured));
    CHECK(target == source);
  };
  check_root(id);
  check_root(caors::type_guid{id});
}

TEST_CASE("冻结计划按 GUID 读写普通标识和类型标识", "[serialization][plan-io]") {
  auto [plans, type] = guid_actor_plans();
  const auto plan = plans.find(type).value();
  const codec_guid_actor source{
      caors::guid::literal("2f6d1f64-7a3a-4db2-9a2d-123456789abc"),
      caors::type_guid{caors::guid::literal("5ed39a97-7b20-4d87-86ac-e62a4a615b10")}};
  auto value = plan.capture(caors::meta::make_any_ref(type, source));
  REQUIRE(value);
  REQUIRE(value->find_field("type"));
  CHECK(value->find_field("type")->content == caors::core::value{source.type.value});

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
  using mapping = std::map<caors::type_guid, int>;
  caors::meta::registry_builder types;
  auto [plans, type] = record_plans<mapping>(types);
  const auto plan = plans.find(type).value();
  const mapping source{
      {caors::type_guid::nil(), 3},
      {caors::type_guid{caors::guid::literal("dba42bc9-a50d-425b-ae54-e34edeeabd64")}, 7}};
  const auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json);
  mapping target;
  REQUIRE(caors::serialization::json::restore_into(plan, target, *json));
  CHECK(target == source);
}

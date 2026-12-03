// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_builtin_guid_codec_built_in_codecs_deserialize_guid_and_type_guid_from_strings_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"

#include <map>
#include <optional>
#include <string_view>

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

TEST_CASE("serialization - built in guid codecs use static capabilities without registration",
          "[serialization]") {
  CHECK_FALSE(caors::meta::find<caors::guid>());
  CHECK_FALSE(caors::meta::find<caors::type_guid>());

  const caors::serialization::codec_capability guid_codec =
      caors::serialization::codec_of<caors::guid>();
  REQUIRE(guid_codec);
  CHECK(guid_codec.type() == caors::meta::id_of<caors::guid>());
  CHECK(guid_codec.can_write());
  CHECK(guid_codec.can_read());
  CHECK(guid_codec.can_make_value());

  const caors::serialization::codec_capability type_guid_codec =
      caors::meta::resolve<caors::type_guid>()
          .get_capability<caors::serialization::codec_capability>();
  REQUIRE(type_guid_codec);
  CHECK(type_guid_codec.type() == caors::meta::id_of<caors::type_guid>());
  CHECK(type_guid_codec.can_write());
  CHECK(type_guid_codec.can_read());
  CHECK(type_guid_codec.can_make_value());

  const std::optional<caors::guid> id = caors::guid::parse("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  REQUIRE(id.has_value());

  const auto owned = caors::any::from(*id);
  const auto value = guid_codec.bind(owned.ref()).make_value({});
  REQUIRE(value.succeeded());
  REQUIRE(value->as_string() != nullptr);
  CHECK(*value->as_string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");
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

  auto json = caors::to_json(plan, source);
  REQUIRE(json);
  CHECK(
      *json ==
      R"({"id":"2f6d1f64-7a3a-4db2-9a2d-123456789abc","type":"5ed39a97-7b20-4d87-86ac-e62a4a615b10"})");
  codec_guid_actor target{};
  REQUIRE(caors::read_json_from(plan, target, *json));
  CHECK(target.id == source.id);
  CHECK(target.type == source.type);

  auto bad = caors::read_json_from(
      plan, target, R"({"id":"00000000-0000-0000-0000-000000000000","type":"invalid-guid"})");
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == caors::serialization::errc::invalid_argument);
  CHECK(bad.error().path == caors::vector<caors::string>{"type"});
  CHECK(target.id == source.id);
  CHECK(target.type == source.type);

  auto bytes = caors::to_messagepack(plan, source);
  REQUIRE(bytes);
  codec_guid_actor binary{};
  REQUIRE(caors::read_messagepack_from(plan, binary, *bytes));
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
  const auto json = caors::to_json(plan, source);
  REQUIRE(json);
  mapping target;
  REQUIRE(caors::read_json_from(plan, target, *json));
  CHECK(target == source);
}

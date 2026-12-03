// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_tuple_variant_rejects_std_pair_length_mismatch_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std pair length mismatch", "[serialization]") {
  require_positional_codec<decltype(pair_actor::entry)>();
  require_serializable_property_type<pair_actor>("caors.test.serialization.pair_actor", "entry",
                                                 &pair_actor::entry);

  pair_actor actor{{7, caors::string{"seven"}}};
  caors::serialization::json_reader input{R"({"entry":[9]})"};
  const caors::error result = caors::deserialize(actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_argument);
  CHECK(actor.entry.first == 7);
  CHECK(actor.entry.second == "seven");
}

// 原测试文件：serialization_tuple_variant_rejects_std_tuple_length_mismatch_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std tuple length mismatch", "[serialization]") {
  require_positional_codec<decltype(tuple_actor::entry)>();
  require_serializable_property_type<tuple_actor>("caors.test.serialization.tuple_actor", "entry",
                                                  &tuple_actor::entry);

  tuple_actor actor{{7, caors::string{"seven"}, 1.5F}};
  caors::serialization::json_reader input{R"({"entry":[9,"nine"]})"};
  const caors::error result = caors::deserialize(actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_argument);
  CHECK(std::get<0>(actor.entry) == 7);
  CHECK(std::get<1>(actor.entry) == "seven");
  CHECK(std::get<2>(actor.entry) == 1.5F);
}

// 原测试文件：serialization_tuple_variant_rejects_std_variant_invalid_data_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std variant invalid data", "[serialization]") {
  require_serializable_property_type<variant_actor>("caors.test.serialization.variant_actor",
                                                    "entry", &variant_actor::entry);

  variant_actor actor{};
  actor.entry = caors::string{"seven"};
  caors::serialization::json_reader invalid_index_input{R"({"entry":[9,"bad"]})"};
  const caors::error invalid_index = caors::deserialize(actor, invalid_index_input);

  CHECK(invalid_index.failed());
  CHECK(invalid_index.code().category() == caors::serialization::error_category());
  CHECK(invalid_index == caors::serialization::errc::invalid_argument);
  REQUIRE(std::holds_alternative<caors::string>(actor.entry));
  CHECK(std::get<caors::string>(actor.entry) == "seven");

  caors::serialization::json_reader invalid_length_input{R"({"entry":[1]})"};
  const caors::error invalid_length = caors::deserialize(actor, invalid_length_input);

  CHECK(invalid_length.failed());
  CHECK(invalid_length.code().category() == caors::serialization::error_category());
  CHECK(invalid_length == caors::serialization::errc::invalid_argument);
  REQUIRE(std::holds_alternative<caors::string>(actor.entry));
  CHECK(std::get<caors::string>(actor.entry) == "seven");
}

// 原测试文件：serialization_tuple_variant_roundtrips_std_pair_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划将异质 pair 字段按具名记录往返", "[serialization]") {
  namespace ser = caors::serialization;
  using entry = decltype(pair_actor::entry);
  constexpr auto entry_id = caors::guid::literal("a7d5df81-0e0b-4b3a-b0b6-06d55b49bb1b");
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<entry>(entry_id)
                    .property<&entry::first>("number")
                    .property<&entry::second>("name")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  REQUIRE_FALSE(types.type<pair_actor>(caors::guid::literal("f7d643eb-47cd-48f9-af67-c606c93da003"))
                    .property<&pair_actor::entry>("entry")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto [plans, type] = record_plans<pair_actor>(types);
  const auto plan = plans.find(type).value();
  const pair_actor actor{{7, caors::string{"seven"}}};
  const auto captured = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(captured);
  const auto* field = captured->find_field("entry");
  REQUIRE(field);
  const std::array fields{
      caors::core::record_field{"number", caors::core::value{7}},
      caors::core::record_field{"name", caors::core::value{std::string_view{"seven"}}}};
  CHECK(field->content == caors::core::value::record(entry_id, fields).value());
  pair_actor decoded{};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *captured));
  CHECK(decoded.entry == actor.entry);
  REQUIRE(caors::read_json_from(plan, decoded, R"({"entry":{"number":9,"name":"nine"}})"));
  CHECK(decoded.entry.first == 9);
  CHECK(decoded.entry.second == "nine");
}

// 原测试文件：serialization_tuple_variant_roundtrips_std_tuple_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std tuple fields", "[serialization]") {
  require_positional_codec<decltype(tuple_actor::entry)>();
  require_serializable_property_type<tuple_actor>("caors.test.serialization.tuple_actor", "entry",
                                                  &tuple_actor::entry);

  tuple_actor actor{{7, caors::string{"seven"}, 1.5F}};

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"entry":[7,"seven",1.5]})");

  tuple_actor decoded{};
  caors::serialization::json_reader input{R"({"entry":[9,"nine",2.5]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(std::get<0>(decoded.entry) == 9);
  CHECK(std::get<1>(decoded.entry) == "nine");
  CHECK(std::get<2>(decoded.entry) == 2.5F);

  const auto codec = caors::serialization::find_codec(caors::meta::find<decltype(actor.entry)>());
  REQUIRE(codec);
  const auto value = codec.bind(caors::any_ref::from(actor.entry)).make_value({});
  REQUIRE(value);
  REQUIRE(value->as_sequence());
  REQUIRE(value->as_sequence()->elements.size() == 3);
  CHECK(*value->as_sequence()->elements[0].content.get_if<std::int64_t>() == 7);
  CHECK(*value->as_sequence()->elements[1].content.as_string() == "seven");
  CHECK(*value->as_sequence()->elements[2].content.get_if<double>() == 1.5);
}

// 原测试文件：serialization_tuple_variant_roundtrips_std_variant_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("记录中的 variant 按稳定标签采集和恢复异质分支", "[serialization]") {
  namespace ser = caors::serialization;
  constexpr auto domain = caors::guid::literal("baa3a517-e409-4d4b-b806-bdf9f4781130");
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types
                    .type<decltype(variant_actor::entry)>(
                        caors::guid::literal("d934e8ab-dbda-42a1-80be-bad5332838a3"))
                    .metadata(ser::variant_schema{domain, {10, 20, 30}})
                    .commit());
  REQUIRE_FALSE(
      types.type<variant_actor>(caors::guid::literal("074b1223-6c61-4caf-9143-ebdaba885239"))
          .property<&variant_actor::entry>("entry")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto [plans, type] = record_plans<variant_actor>(types);
  const auto plan = plans.find(type).value();
  const variant_actor actor{caors::string{"seven"}};
  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value);
  const auto* entry = value->find_field("entry");
  REQUIRE(entry);
  CHECK(entry->content == caors::core::value::tagged(caors::core::scoped_tag{domain, 20},
                                                     caors::core::value{std::string_view{"seven"}})
                              .value());
  variant_actor decoded{2.5F};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  CHECK(decoded.entry == actor.entry);
  const variant_actor next{2.5F};
  const auto json = caors::to_json(plan, next);
  REQUIRE(json);
  REQUIRE(caors::read_json_from(plan, decoded, *json));
  CHECK(decoded.entry == next.entry);
}

namespace {
struct repeated_variant_actor {
  std::variant<int, int, std::unique_ptr<int>> entry{std::in_place_index<0>, 3};
};
} // namespace

TEST_CASE("只移动宿主按重复候选的下标解码，载荷失败保留原分支", "[serialization]") {
  require_serializable_property_type<repeated_variant_actor>(
      "caors.test.serialization.repeated_variant_actor", "entry", &repeated_variant_actor::entry);
  repeated_variant_actor actor;
  caors::serialization::json_reader actor_input{R"({"entry":[1,"bad"]})"};
  REQUIRE(caors::deserialize(actor, actor_input).failed());
  REQUIRE(actor.entry.index() == 0);
  CHECK(std::get<0>(actor.entry) == 3);
  caors::serialization::json_reader next_input{R"({"entry":[1,11]})"};
  REQUIRE(caors::deserialize(actor, next_input).succeeded());
  REQUIRE(actor.entry.index() == 1);
  CHECK(std::get<1>(actor.entry) == 11);
  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"entry":[1,11]})");
  auto dom = caors::serialization::parse_json(text_output.text());
  REQUIRE(dom);
  repeated_variant_actor decoded;
  caors::serialization::field_value_reader dom_reader{*dom};
  REQUIRE(caors::deserialize(decoded, dom_reader).succeeded());
  REQUIRE(decoded.entry.index() == 1);
  CHECK(std::get<1>(decoded.entry) == 11);
}

TEST_CASE("旧数组格式由当前注册表为 pair 字段显式选择", "[serialization]") {
  caors::meta::registry registry;
  caors::meta::context types{registry};
  caors::serialization::context context;
  context.type_context = &types;

  REQUIRE_FALSE(caors::registration::type_<pair_actor>(types, "local.pair_actor")
                    .meta()
                    .property("entry", &pair_actor::entry)
                    .serialization()
                    .commit());
  pair_actor actor{{7, caors::string{"seven"}}};
  caors::serialization::json_field_writer missing_writer;
  CHECK(caors::serialize(context, actor, missing_writer) ==
        caors::serialization::errc::unsupported);
  caors::serialization::json_reader actor_input{R"({"entry":[9,"nine"]})"};
  REQUIRE(caors::deserialize(context, actor, actor_input) ==
          caors::serialization::errc::unsupported);
  CHECK(actor.entry.first == 7);
  CHECK(actor.entry.second == "seven");

  using entry_type = decltype(actor.entry);
  const auto name = caors::meta::resolve<entry_type>(types).name().view();
  REQUIRE_FALSE(caors::registration::type_<entry_type>(types, name)
                    .meta()
                    .capability(caors::serialization::positional_codec())
                    .commit());
  caors::serialization::json_reader next_input{R"({"entry":[9,"nine"]})"};
  REQUIRE_FALSE(caors::deserialize(context, actor, next_input));
  caors::serialization::json_field_writer writer;
  REQUIRE(caors::serialize(context, actor, writer).succeeded());
  const auto& json = writer.text();
  CHECK(json == R"({"entry":[9,"nine"]})");
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_tuple_variant_rejects_std_pair_length_mismatch_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "owned_int_test_support.h"
#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std pair length mismatch", "[serialization]") {
  using entry = decltype(pair_actor::entry);
  require_positional_codec<entry>();
  const auto codec = caors::serialization::find_codec(caors::meta::find<entry>());
  REQUIRE(codec);
  pair_actor actor{{7, caors::string{"seven"}}};
  caors::serialization::json_reader input{R"([9])"};
  const auto result = codec.bind(caors::any_ref::from(actor.entry)).read({}, input);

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
  using entry = decltype(tuple_actor::entry);
  require_positional_codec<entry>();
  const auto codec = caors::serialization::find_codec(caors::meta::find<entry>());
  REQUIRE(codec);
  tuple_actor actor{{7, caors::string{"seven"}, 1.5F}};
  caors::serialization::json_reader input{R"([9,"nine"])"};
  const auto result = codec.bind(caors::any_ref::from(actor.entry)).read({}, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_argument);
  CHECK(std::get<0>(actor.entry) == 7);
  CHECK(std::get<1>(actor.entry) == "seven");
  CHECK(std::get<2>(actor.entry) == 1.5F);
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
  using entry = decltype(tuple_actor::entry);
  require_positional_codec<entry>();
  const auto codec = caors::serialization::find_codec(caors::meta::find<entry>());
  REQUIRE(codec);

  tuple_actor actor{{7, caors::string{"seven"}, 1.5F}};
  caors::serialization::text_writer out;
  REQUIRE(codec.bind(caors::any_ref::from(actor.entry)).write({}, out).succeeded());
  CHECK(out.text() == R"([7,"seven",1.5])");

  tuple_actor decoded{};
  caors::serialization::json_reader input{R"([9,"nine",2.5])"};
  REQUIRE(codec.bind(caors::any_ref::from(decoded.entry)).read({}, input).succeeded());
  CHECK(std::get<0>(decoded.entry) == 9);
  CHECK(std::get<1>(decoded.entry) == "nine");
  CHECK(std::get<2>(decoded.entry) == 2.5F);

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
  for (auto bad : {R"({"entry":{"$case":40,"$value":1}})", R"({"entry":{"$case":10}})",
                   R"({"entry":{"$case":10,"$value":"bad"}})"}) {
    REQUIRE_FALSE(caors::read_json_from(plan, decoded, bad));
    CHECK(decoded.entry == next.entry);
  }
}

namespace {
struct repeated_variant_actor {
  std::variant<int, int, std::unique_ptr<int>> entry{std::in_place_index<0>, 3};
};
} // namespace

TEST_CASE("只移动宿主按稳定标签恢复同类型的不同分支", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(register_owned_int(types));
  REQUIRE_FALSE(types
                    .type<decltype(repeated_variant_actor::entry)>(
                        caors::guid::literal("1ba2486e-dc4e-4139-abde-4be6edfcaba0"))
                    .metadata(ser::variant_schema{
                        caors::guid::literal("3e319834-f68a-4258-b102-a0e61374da2e"), {90, 40, 70}})
                    .commit());
  REQUIRE_FALSE(types
                    .type<repeated_variant_actor>(
                        caors::guid::literal("8c5f860d-e704-4f65-abbc-bf48dece9106"))
                    .property<&repeated_variant_actor::entry>("entry")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto [plans, type] = record_plans<repeated_variant_actor>(types);
  const auto plan = plans.find(type).value();
  repeated_variant_actor actor;
  REQUIRE_FALSE(caors::read_json_from(plan, actor, R"({"entry":{"$case":40,"$value":"bad"}})"));
  REQUIRE(actor.entry.index() == 0);
  CHECK(std::get<0>(actor.entry) == 3);
  REQUIRE(caors::read_json_from(plan, actor, R"({"entry":{"$case":40,"$value":11}})"));
  REQUIRE(actor.entry.index() == 1);
  CHECK(std::get<1>(actor.entry) == 11);
  const auto json = caors::to_json(plan, actor);
  REQUIRE(json);
  CHECK(*json == R"({"entry":{"$case":40,"$value":11}})");
  actor.entry.emplace<2>(std::make_unique<int>(12));
  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value);
  repeated_variant_actor decoded;
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  REQUIRE(decoded.entry.index() == 2);
  REQUIRE(std::get<2>(decoded.entry));
  CHECK(*std::get<2>(decoded.entry) == 12);
}

TEST_CASE("位置 Codec 按注册表选择，异质 pair 解码失败保留原值", "[serialization]") {
  using entry = decltype(pair_actor::entry);
  namespace ser = caors::serialization;
  caors::meta::registry registry;
  caors::meta::context types{registry};
  ser::context ctx;
  ctx.type_context = &types;
  const auto intrinsic = caors::meta::resolve<entry>(types);
  CHECK_FALSE(ser::find_codec(intrinsic));
  REQUIRE_FALSE(caors::registration::type_<entry>(types, intrinsic.name().view())
                    .meta()
                    .capability(ser::positional_codec())
                    .commit());
  const auto local = caors::meta::find<entry>(types);
  entry native{7, "seven"};
  const auto codec = ser::find_codec(local).bind(caors::meta::make_any_ref(local, native));
  REQUIRE(codec);
  ser::json_reader bad{R"([9,{}])"};
  CHECK(codec.read(ctx, bad).failed());
  CHECK(native == entry{7, "seven"});
  ser::json_reader good{R"([9,"nine"])"};
  REQUIRE(codec.read(ctx, good).succeeded());
  ser::json_field_writer writer;
  REQUIRE(codec.write(ctx, writer).succeeded());
  CHECK(writer.text() == R"([9,"nine"])");
}

TEST_CASE("位置 Codec 支持空元组，遇到只读位置保留可写前缀", "[serialization]") {
  namespace ser = caors::serialization;
  std::tuple<> empty;
  require_positional_codec<decltype(empty)>();
  const auto empty_codec =
      ser::find_codec(caors::meta::find<decltype(empty)>()).bind(caors::any_ref::from(empty));
  REQUIRE(empty_codec);
  ser::json_field_writer writer;
  REQUIRE(empty_codec.write({}, writer).succeeded());
  CHECK(writer.text() == "[]");
  ser::json_reader input{"[]"};
  REQUIRE(empty_codec.read({}, input).succeeded());
  auto value = empty_codec.make_value({});
  REQUIRE(value);
  REQUIRE(value->as_sequence());
  CHECK(value->as_sequence()->elements.empty());

  std::pair<int, const int> mixed{3, 4};
  require_positional_codec<decltype(mixed)>();
  const auto mixed_codec =
      ser::find_codec(caors::meta::find<decltype(mixed)>()).bind(caors::any_ref::from(mixed));
  REQUIRE(mixed_codec);
  ser::json_reader invalid{"[8,9]"};
  CHECK(mixed_codec.read({}, invalid) == ser::errc::invalid_field);
  CHECK(mixed.first == 3);
  CHECK(mixed.second == 4);
}

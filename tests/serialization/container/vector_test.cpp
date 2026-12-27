// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_vector_deserializes_vector_fields_from_arrays_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/json.h"
#include "caors/serialization/yaml/plan.h"
#include "owned_int_test_support.h"

using namespace caors::tests::serialization;

namespace {

struct sequence_view_vector_actor {
  caors::vector<int> scores{};
};

} // namespace

TEST_CASE("serialization - deserializes vector fields from arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<vector_actor, &vector_actor::scores>(
      caors::guid::literal("019e21ae-9c10-4cdf-b161-2838ea715cd3"), "scores");
  const auto plan = plans.find(type).value();

  caors::vector<caors::sequence_element> scores;
  scores.push_back({{}, caors::value(std::int64_t{5})});
  scores.push_back({{}, caors::value(std::int64_t{6})});

  caors::vector<caors::record_field> members;
  members.push_back(caors::record_field{
      "scores",
      caors::value::sequence(caors::sequence_mode::positional, scores).value(),
  });

  vector_actor actor{};
  const auto result =
      plan.restore_into(caors::meta::make_any_ref(type, actor),
                        caors::value::record(type.stable_id().value(), members).value());

  REQUIRE(result.ok());
  REQUIRE(actor.scores.size() == 2);
  CHECK(actor.scores[0] == 5);
  CHECK(actor.scores[1] == 6);
}

TEST_CASE("向量字段按冻结的序列策略读写", "[serialization]") {
  auto [plans, type] =
      single_field_plans<sequence_view_vector_actor, &sequence_view_vector_actor::scores>(
          caors::guid::literal("bcdcc18e-3428-5531-9c0a-2cfa1886142e"), "scores");
  const auto plan = plans.find(type).value();

  const auto schema = plan.export_schema().value();
  const auto& record = std::get<caors::serialization::schema_record>(schema.nodes()[schema.root()]);
  REQUIRE(record.fields.size() == 1);
  CHECK(record.fields.front().name == "scores");
  CHECK(std::holds_alternative<caors::serialization::schema_sequence>(
      schema.nodes()[record.fields.front().child]));

  sequence_view_vector_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(text.value() == R"({"scores":[1,2]})");

  sequence_view_vector_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"scores":[3,4]})");

  REQUIRE(result.ok());
  REQUIRE(decoded.scores.size() == 2);
  CHECK(decoded.scores[0] == 3);
  CHECK(decoded.scores[1] == 4);
}

// 原测试文件：serialization_vector_recursively_serializes_codec_values_inside_vectors_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划按 GUID 字符串读写向量字段", "[serialization]") {
  auto [plans, type] = single_field_plans<guid_vector_actor, &guid_vector_actor::ids>(
      caors::guid::literal("019e21ae-9c10-4cdf-b161-2838ea715cd2"), "ids");
  const auto plan = plans.find(type).value();

  const std::optional<caors::guid> first =
      caors::guid::parse("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  const std::optional<caors::guid> second =
      caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());

  guid_vector_actor actor{};
  actor.ids.push_back(*first);
  actor.ids.push_back(*second);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(
      text.value() ==
      R"({"ids":["2f6d1f64-7a3a-4db2-9a2d-123456789abc","5ed39a97-7b20-4d87-86ac-e62a4a615b10"]})");

  guid_vector_actor decoded{};
  const auto result = caors::serialization::json::restore_into(
      plan, decoded,
      R"({"ids":["5ed39a97-7b20-4d87-86ac-e62a4a615b10","2f6d1f64-7a3a-4db2-9a2d-123456789abc"]})");

  REQUIRE(result.ok());
  REQUIRE(decoded.ids.size() == 2);
  CHECK(decoded.ids[0] == *second);
  CHECK(decoded.ids[1] == *first);
}

// 原测试文件：serialization_vector_recursively_serializes_nested_vector_values_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - recursively serializes nested vector values", "[serialization]") {
  auto [plans, type] =
      single_field_plans<nested_vector_values_actor, &nested_vector_values_actor::groups>(
          caors::guid::literal("019e21ae-9c10-4cdf-b161-2838ea715cd1"), "groups");
  const auto plan = plans.find(type).value();

  nested_vector_values_actor actor{};
  actor.groups.push_back(caors::vector<int>{1, 2});
  actor.groups.push_back(caors::vector<int>{3});

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(text.value() == R"({"groups":[[1,2],[3]]})");

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value.ok());
  const caors::record_field* groups = value->find_field("groups");
  REQUIRE(groups != nullptr);
  REQUIRE(groups->content.as_sequence());
  REQUIRE(groups->content.as_sequence()->elements.size() == 2);
  CHECK(*groups->content.as_sequence()
             ->elements[0]
             .content.as_sequence()
             ->elements[1]
             .content.get_if<std::int64_t>() == 2);

  nested_vector_values_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"groups":[[4,5],[6]]})");
  REQUIRE(result.ok());
  REQUIRE(decoded.groups.size() == 2);
  REQUIRE(decoded.groups[0].size() == 2);
  CHECK(decoded.groups[0][0] == 4);
  CHECK(decoded.groups[0][1] == 5);
  REQUIRE(decoded.groups[1].size() == 1);
  CHECK(decoded.groups[1][0] == 6);
}

// 原测试文件：serialization_vector_recursively_serializes_vector_struct_elements_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - recursively serializes vector struct elements", "[serialization]") {
  namespace ser = caors::serialization;
  constexpr auto stats_id = caors::guid::literal("c8703a10-37f6-4732-9c7d-3852a79002ca");
  constexpr auto actor_id = caors::guid::literal("9bb7bb1b-65e2-4b86-95b4-faf7f457437a");
  caors::meta::registry_builder types;
  REQUIRE(types.type<nested_stats>(caors::stable_type_id{stats_id})
              .property<&nested_stats::level>("level")
              .property<&nested_stats::score>("score")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(types.type<nested_vector_actor>(caors::stable_type_id{actor_id})
              .property<&nested_vector_actor::stats>("stats")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root<nested_vector_actor>(ser::plan_operation::capture |
                                             ser::plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  const auto type = registry.resolve<nested_vector_actor>();
  const auto plan = plans.find(type).value();

  nested_vector_actor actor{};
  actor.stats.push_back(nested_stats{1, 2.5F});
  actor.stats.push_back(nested_stats{3, 4.5F});

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"stats":[{"level":1,"score":2.5},{"level":3,"score":4.5}]})");

  caors::vector<caors::record_field> first_stats;
  first_stats.push_back(caors::record_field{
      "level",
      caors::value(std::int64_t{7}),
  });
  first_stats.push_back(caors::record_field{
      "score",
      caors::value(8.5F),
  });

  caors::vector<caors::sequence_element> stats_array;
  stats_array.push_back({{}, caors::value::record(stats_id, first_stats).value()});

  caors::vector<caors::record_field> members;
  members.push_back(caors::record_field{
      "stats",
      caors::value::sequence(caors::sequence_mode::positional, stats_array).value(),
  });

  nested_vector_actor decoded{};
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, decoded),
                                        caors::value::record(actor_id, members).value());

  REQUIRE(result.ok());
  REQUIRE(decoded.stats.size() == 1);
  CHECK(decoded.stats[0].level == 7);
  CHECK(decoded.stats[0].score == Catch::Approx(8.5));
}

// 原测试文件：serialization_vector_roundtrips_unique_pointer_vectors_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("指针向量字段必须显式声明元素的持久化表示", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<unique_ptr_vector_actor>(
                  caors::stable_type_id::literal("e4ca2fda-4b98-4666-ae66-2f6a53c979d8"))
              .property<&unique_ptr_vector_actor::values>("values")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  const auto registry = types.build().value();
  for (auto op : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder builder{registry};
    REQUIRE(builder.add_root<unique_ptr_vector_actor>(op).ok());
    const auto rejected = builder.build();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
    REQUIRE_FALSE(rejected.error().path.empty());
    CHECK(rejected.error().path.front() == "values");
  }
}

TEST_CASE("显式选择可空整数表示后独占指针向量可以读写", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(register_owned_int(types).ok());
  REQUIRE(types
              .type<unique_ptr_vector_actor>(
                  caors::stable_type_id::literal("e4ca2fda-4b98-4666-ae66-2f6a53c979d8"))
              .property<&unique_ptr_vector_actor::values>("values")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [plans, type] = record_plans<unique_ptr_vector_actor>(types);
  const auto plan = plans.find(type).value();
  unique_ptr_vector_actor actor{};
  actor.values.push_back(std::make_unique<int>(7));
  actor.values.push_back(std::unique_ptr<int>{});
  actor.values.push_back(std::make_unique<int>(9));

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"values":[7,null,9]})");

  unique_ptr_vector_actor decoded{};
  REQUIRE(caors::serialization::json::restore_into(plan, decoded, R"({"values":[4,null,6]})"));
  auto* before = decoded.values.front().get();
  CHECK_FALSE(caors::serialization::json::restore_into(plan, decoded, R"({"values":[1,"bad"]})"));
  CHECK(decoded.values.front().get() == before);
  REQUIRE(decoded.values.size() == 3);
  REQUIRE(decoded.values[0] != nullptr);
  CHECK(*decoded.values[0] == 4);
  CHECK(decoded.values[1] == nullptr);
  REQUIRE(decoded.values[2] != nullptr);
  CHECK(*decoded.values[2] == 6);
}

// 原测试文件：serialization_vector_serializes_vector_fields_as_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes vector fields as arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<vector_actor, &vector_actor::scores>(
      caors::guid::literal("019e21ae-9c10-4cdf-b161-2838ea715cd3"), "scores");
  const auto plan = plans.find(type).value();

  vector_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);
  actor.scores.push_back(3);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.ok());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value.ok());
  const caors::record_field* scores = value->find_field("scores");
  REQUIRE(scores != nullptr);
  REQUIRE(scores->content.as_sequence());
  REQUIRE(scores->content.as_sequence()->elements.size() == 3);
  CHECK(*scores->content.as_sequence()->elements[2].content.get_if<std::int64_t>() == 3);
}

namespace {
struct bit_vector_actor {
  std::vector<bool> flags;
};
} // namespace

TEST_CASE("位向量在 JSON 和不可变值中保持布尔数组", "[serialization]") {
  auto [plans, type] = single_field_plans<bit_vector_actor, &bit_vector_actor::flags>(
      caors::guid::literal("019e21ae-9c10-4cdf-b161-2838ea715cd4"), "flags");
  const auto plan = plans.find(type).value();
  bit_vector_actor source{{true, false, true}};
  auto json = caors::serialization::json::encode(plan, source);
  REQUIRE(json.ok());
  CHECK(json.value() == R"({"flags":[true,false,true]})");
  bit_vector_actor decoded{{false}};
  REQUIRE(caors::serialization::json::restore_into(plan, decoded, json.value()).ok());
  CHECK(decoded.flags == source.flags);
  auto value = plan.capture(caors::meta::make_any_ref(type, source));
  REQUIRE(value.ok());
  auto* flags = value->find_field("flags");
  REQUIRE(flags);
  REQUIRE(flags->content.as_sequence());
  REQUIRE(flags->content.as_sequence()->elements.size() == 3);
  CHECK(*flags->content.as_sequence()->elements[0].content.get_if<bool>());
  CHECK_FALSE(*flags->content.as_sequence()->elements[1].content.get_if<bool>());
  CHECK(*flags->content.as_sequence()->elements[2].content.get_if<bool>());
}

TEST_CASE("YAML Plan 读取失败保留宿主", "[serialization][yaml]") {
  namespace yaml = caors::serialization::yaml;
  auto [plans, type] =
      single_field_plans<sequence_view_vector_actor, &sequence_view_vector_actor::scores>(
          caors::guid::literal("94fafbbb-05fe-4305-b2ed-8ed10d84428e"), "scores");
  const auto plan = plans.find(type).value();
  sequence_view_vector_actor actor{{2, 3}};
  auto text = yaml::encode(plan, actor);
  REQUIRE(text);
  sequence_view_vector_actor target{};
  REQUIRE(yaml::restore_into(plan, target, *text));
  CHECK(target.scores == actor.scores);
  CHECK_FALSE(yaml::restore_into(plan, target, "scores: [9, broken]"));
  CHECK(target.scores == actor.scores);
}

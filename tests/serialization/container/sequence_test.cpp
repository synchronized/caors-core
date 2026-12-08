// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_sequence_deserializes_list_fields_from_arrays_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes list fields from arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<list_actor, &list_actor::scores>(
      caors::guid::literal("36a1fa47-be5d-591c-b11c-46609195aab7"), "scores");
  const auto plan = plans.find(type).value();

  caors::containers::vector<caors::data::sequence_element> scores;
  scores.push_back({{}, caors::data::value(std::int64_t{5})});
  scores.push_back({{}, caors::data::value(std::int64_t{6})});

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "scores",
      caors::data::value::sequence(caors::data::sequence_mode::positional, scores).value(),
  });

  list_actor actor{};
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, actor),
                                        caors::data::value::record(type.guid(), members).value());

  REQUIRE(result.succeeded());
  REQUIRE(actor.scores.size() == 2);
  auto iterator = actor.scores.begin();
  CHECK(*iterator == 5);
  ++iterator;
  CHECK(*iterator == 6);
}

// 原测试文件：serialization_sequence_generic_sequence_traits_work_without_type_registration_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - generic sequence traits work without type registration",
          "[serialization]") {
  auto [plans, type] = single_field_plans<custom_sequence_actor, &custom_sequence_actor::scores>(
      caors::guid::literal("52c14420-1fb8-5ed3-8f9b-1b43dbf505b3"), "scores");
  const auto plan = plans.find(type).value();

  custom_sequence_actor actor{};
  actor.scores.values.push_back(4);
  actor.scores.values.push_back(5);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[4,5]})");

  caors::containers::vector<caors::data::sequence_element> values;
  values.push_back({{}, caors::data::value(std::int64_t{8})});
  values.push_back({{}, caors::data::value(std::int64_t{9})});

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "scores",
      caors::data::value::sequence(caors::data::sequence_mode::positional, values).value(),
  });

  custom_sequence_actor decoded{};
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, decoded),
                                        caors::data::value::record(type.guid(), members).value());

  REQUIRE(result.succeeded());
  REQUIRE(decoded.scores.values.size() == 2);
  CHECK(decoded.scores.values[0] == 8);
  CHECK(decoded.scores.values[1] == 9);
}

// 原测试文件：serialization_sequence_rejects_std_array_length_mismatch_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std array length mismatch", "[serialization]") {
  auto [plans, type] = single_field_plans<array_actor, &array_actor::scores>(
      caors::guid::literal("726ae26c-c1cb-523f-8414-76bcb0253507"), "scores");
  const auto plan = plans.find(type).value();

  array_actor actor{{1, 2, 3}};
  const auto result = caors::serialization::json::restore_into(plan, actor, R"({"scores":[5,6]})");

  REQUIRE(result.failed());
  CHECK(result.error().cause.code().category() == caors::serialization::error_category());
  CHECK(result.error().cause == caors::serialization::errc::invalid_argument);
  CHECK(actor.scores == std::array<int, 3>{1, 2, 3});
}

TEST_CASE("借用序列字段不能通过内建 Sequence 获得持久化资格", "[serialization]") {
  using namespace caors;
  namespace ser = caors::serialization;
  meta::registry_builder types;
  SECTION("默认策略") {}
  SECTION("显式选择 Sequence") {
    REQUIRE_FALSE(types.type<std::span<int>>(guid::literal("c6943dc5-6625-4418-bf18-cf682e062ad4"))
                      .metadata(ser::use_capability<meta::cap::sequence>{})
                      .commit());
  }
  REQUIRE_FALSE(types.type<span_actor>(guid::literal("b5bdd469-0406-4a89-905f-e2135122dc33"))
                    .property<&span_actor::scores>("scores")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto registry = types.build().value();
  for (auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder plans{registry};
    REQUIRE_FALSE(plans.add_root<span_actor>(operation));
    auto rejected = plans.build();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
    REQUIRE(rejected.error().path.size() == 1);
    CHECK(rejected.error().path.front() == "scores");
  }
}

// 原测试文件：serialization_sequence_roundtrips_std_array_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std array fields", "[serialization]") {
  auto [plans, type] = single_field_plans<array_actor, &array_actor::scores>(
      caors::guid::literal("726ae26c-c1cb-523f-8414-76bcb0253507"), "scores");
  const auto plan = plans.find(type).value();

  array_actor actor{{1, 2, 3}};

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  array_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"scores":[5,6,7]})");

  REQUIRE(result.succeeded());
  CHECK(decoded.scores == std::array<int, 3>{5, 6, 7});
}

// 原测试文件：serialization_sequence_roundtrips_std_deque_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std deque fields", "[serialization]") {
  auto [plans, type] = single_field_plans<deque_actor, &deque_actor::scores>(
      caors::guid::literal("63cde9b9-8190-5c23-9814-b21fe7758024"), "scores");
  const auto plan = plans.find(type).value();

  deque_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);
  actor.scores.push_back(3);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  deque_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"scores":[5,6]})");

  REQUIRE(result.succeeded());
  REQUIRE(decoded.scores.size() == 2);
  CHECK(decoded.scores[0] == 5);
  CHECK(decoded.scores[1] == 6);
}

// 原测试文件：serialization_sequence_roundtrips_std_forward_list_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std forward list fields", "[serialization]") {
  auto [plans, type] = single_field_plans<forward_list_actor, &forward_list_actor::scores>(
      caors::guid::literal("95b3c024-01dd-577e-be32-9665a561e10e"), "scores");
  const auto plan = plans.find(type).value();

  forward_list_actor actor{};
  actor.scores.assign({1, 2, 3});

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  forward_list_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"scores":[5,6]})");

  REQUIRE(result.succeeded());
  auto iterator = decoded.scores.begin();
  REQUIRE(iterator != decoded.scores.end());
  CHECK(*iterator == 5);
  ++iterator;
  REQUIRE(iterator != decoded.scores.end());
  CHECK(*iterator == 6);
  ++iterator;
  CHECK(iterator == decoded.scores.end());
}

// 原测试文件：serialization_sequence_serializes_list_fields_as_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes list fields as arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<list_actor, &list_actor::scores>(
      caors::guid::literal("36a1fa47-be5d-591c-b11c-46609195aab7"), "scores");
  const auto plan = plans.find(type).value();

  list_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);
  actor.scores.push_back(3);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value.succeeded());
  const caors::data::record_field* scores = value->find_field("scores");
  REQUIRE(scores != nullptr);
  REQUIRE(scores->content.as_sequence());
  REQUIRE(scores->content.as_sequence()->elements.size() == 3);
  CHECK(*scores->content.as_sequence()->elements[2].content.get_if<std::int64_t>() == 3);
}

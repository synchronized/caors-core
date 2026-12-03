// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_sequence_deserializes_list_fields_from_arrays_test.cpp

#include "caors/serialization/error.h"
#include "serialization_test_support.h"

#include "caors/memory/stack.h"
#include "caors/memory/tracking.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes list fields from arrays", "[serialization]") {
  require_serializable_property_type<list_actor>("caors.test.serialization.list_actor", "scores",
                                                 &list_actor::scores);

  caors::vector<caors::core::sequence_element> scores;
  scores.push_back({{}, caors::core::value(std::int64_t{5})});
  scores.push_back({{}, caors::core::value(std::int64_t{6})});

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "scores",
      caors::core::value::sequence(caors::core::sequence_mode::positional, scores).value(),
  });

  list_actor actor{};
  const caors::error result =
      caors::read_value_from(actor, caors::core::value::record({}, members).value());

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
  require_serializable_property_type<custom_sequence_actor>(
      "caors.test.serialization.custom_sequence_actor", "scores", &custom_sequence_actor::scores);

  custom_sequence_actor actor{};
  actor.scores.values.push_back(4);
  actor.scores.values.push_back(5);

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[4,5]})");

  caors::vector<caors::core::sequence_element> values;
  values.push_back({{}, caors::core::value(std::int64_t{8})});
  values.push_back({{}, caors::core::value(std::int64_t{9})});

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "scores",
      caors::core::value::sequence(caors::core::sequence_mode::positional, values).value(),
  });

  custom_sequence_actor decoded{};
  const caors::error result =
      caors::read_value_from(decoded, caors::core::value::record({}, members).value());

  REQUIRE(result.succeeded());
  REQUIRE(decoded.scores.values.size() == 2);
  CHECK(decoded.scores.values[0] == 8);
  CHECK(decoded.scores.values[1] == 9);
}

// 原测试文件：serialization_sequence_rejects_std_array_length_mismatch_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects std array length mismatch", "[serialization]") {
  require_serializable_property_type<array_actor>("caors.test.serialization.array_actor", "scores",
                                                  &array_actor::scores);

  array_actor actor{{1, 2, 3}};
  caors::serialization::json_reader input{R"({"scores":[5,6]})"};
  const caors::error result = caors::deserialize(actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_argument);
  CHECK(actor.scores == std::array<int, 3>{1, 2, 3});
}

TEST_CASE("冻结 Plan 对借用序列先验证再写入调用方缓冲", "[serialization][memory]") {
  using namespace caors;
  namespace ser = caors::serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<std::span<int>>(guid::literal("c6943dc5-6625-4418-bf18-cf682e062ad4"))
                    .metadata(ser::use_capability<meta::cap::sequence>{})
                    .commit());
  REQUIRE_FALSE(types.type<span_actor>(guid::literal("b5bdd469-0406-4a89-905f-e2135122dc33"))
                    .property<&span_actor::scores>("scores")
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE_FALSE(
      plans.add_root<span_actor>(ser::plan_operation::capture | ser::plan_operation::restore_into));
  auto frozen = plans.build();
  REQUIRE(frozen);
  auto compiled = frozen->find(registry.resolve<span_actor>()).value();
  std::array<int, 3> storage{1, 2, 3};
  span_actor target{std::span<int>{storage}};
  constexpr auto valid = R"({"scores":[5,6,7]})";
  REQUIRE(ser::to_json(compiled, target).value() == R"({"scores":[1,2,3]})");
  for (auto input : {valid, R"({"scores":[5,6]})"}) {
    auto denied = ser::read_json_from(compiled, target, input);
    REQUIRE_FALSE(denied);
    CHECK(denied.error().cause == ser::errc::unsupported);
    CHECK(storage == std::array<int, 3>{1, 2, 3});
  }
  tracking_resource scratch{&get_system_memory_resource()};
  ser::execution_options options{.scratch_resource = &scratch, .allow_caller_buffer_write = true};
  auto mismatch = ser::read_json_from(compiled, target, R"({"scores":[5,6]})", options);
  REQUIRE_FALSE(mismatch);
  CHECK(mismatch.error().cause == ser::errc::invalid_argument);
  CHECK(storage == std::array<int, 3>{1, 2, 3});
  CHECK_FALSE(ser::read_json_from(compiled, target, R"({"scores":[5,"invalid",7]})", options));
  CHECK(storage == std::array<int, 3>{1, 2, 3});
  REQUIRE(ser::read_json_from(compiled, target, valid, options));
  CHECK(storage == std::array<int, 3>{5, 6, 7});
  CHECK(scratch.statistics().allocation_count > 0);
  CHECK(scratch.statistics().bytes_in_use == 0);
}

// 原测试文件：serialization_sequence_roundtrips_std_array_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std array fields", "[serialization]") {
  require_serializable_property_type<array_actor>("caors.test.serialization.array_actor", "scores",
                                                  &array_actor::scores);

  array_actor actor{{1, 2, 3}};

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  array_actor decoded{};
  caors::serialization::json_reader input{R"({"scores":[5,6,7]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(decoded.scores == std::array<int, 3>{5, 6, 7});
}

// 原测试文件：serialization_sequence_roundtrips_std_deque_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std deque fields", "[serialization]") {
  require_serializable_property_type<deque_actor>("caors.test.serialization.deque_actor", "scores",
                                                  &deque_actor::scores);

  deque_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);
  actor.scores.push_back(3);

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  deque_actor decoded{};
  caors::serialization::json_reader input{R"({"scores":[5,6]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  REQUIRE(decoded.scores.size() == 2);
  CHECK(decoded.scores[0] == 5);
  CHECK(decoded.scores[1] == 6);
}

// 原测试文件：serialization_sequence_roundtrips_std_forward_list_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std forward list fields", "[serialization]") {
  require_serializable_property_type<forward_list_actor>(
      "caors.test.serialization.forward_list_actor", "scores", &forward_list_actor::scores);

  forward_list_actor actor{};
  actor.scores.assign({1, 2, 3});

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  forward_list_actor decoded{};
  caors::serialization::json_reader input{R"({"scores":[5,6]})"};
  const caors::error result = caors::deserialize(decoded, input);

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
  require_serializable_property_type<list_actor>("caors.test.serialization.list_actor", "scores",
                                                 &list_actor::scores);

  list_actor actor{};
  actor.scores.push_back(1);
  actor.scores.push_back(2);
  actor.scores.push_back(3);

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"scores":[1,2,3]})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* scores = value->find_field("scores");
  REQUIRE(scores != nullptr);
  REQUIRE(scores->content.as_sequence());
  REQUIRE(scores->content.as_sequence()->elements.size() == 3);
  CHECK(*scores->content.as_sequence()->elements[2].content.get_if<std::int64_t>() == 3);
}

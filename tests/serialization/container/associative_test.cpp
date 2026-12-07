// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_associative_deserializes_hash_map_fields_from_dictionaries_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash map fields from dictionaries", "[serialization]") {
  auto [plans, type] = single_field_plans<map_actor, &map_actor::labels>(
      caors::guid::literal("2d9a6dca-30f4-52ab-959a-44d9c8fc03b0"), "labels");
  const auto plan = plans.find(type).value();

  caors::containers::vector<caors::data::map_entry> entries;
  entries.push_back(caors::data::map_entry{
      caors::data::value(std::int64_t{1}),
      caors::data::value(std::string_view{"one"}),
  });
  entries.push_back(caors::data::map_entry{
      caors::data::value(std::int64_t{2}),
      caors::data::value(std::string_view{"two"}),
  });

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "labels",
      caors::data::value::map(entries).value(),
  });

  map_actor actor{};
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, actor),
                                        caors::data::value::record(type.guid(), members).value());

  REQUIRE(result.succeeded());
  REQUIRE(actor.labels.size() == 2);
  CHECK(actor.labels.at(1) == "one");
  CHECK(actor.labels.at(2) == "two");
}

// 原测试文件：serialization_associative_deserializes_hash_map_fields_from_pair_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash map fields from pair arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<map_actor, &map_actor::labels>(
      caors::guid::literal("2d9a6dca-30f4-52ab-959a-44d9c8fc03b0"), "labels");
  const auto plan = plans.find(type).value();

  map_actor actor{};
  const auto result =
      caors::serialization::json::restore_into(plan, actor, R"({"labels":[[3,"three"]]})");

  REQUIRE(result.succeeded());
  REQUIRE(actor.labels.size() == 1);
  CHECK(actor.labels.at(3) == "three");
}

// 原测试文件：serialization_associative_deserializes_hash_set_fields_from_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash set fields from arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<set_actor, &set_actor::ids>(
      caors::guid::literal("ea810e9b-07eb-5281-9e2b-e4d471f779ed"), "ids");
  const auto plan = plans.find(type).value();

  caors::containers::vector<caors::data::map_entry> ids;
  ids.push_back({caors::data::value(std::int64_t{1}), {}});
  ids.push_back({caors::data::value(std::int64_t{2}), {}});

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "ids",
      caors::data::value::map(ids).value(),
  });

  set_actor actor{};
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, actor),
                                        caors::data::value::record(type.guid(), members).value());

  REQUIRE(result.succeeded());
  REQUIRE(actor.ids.size() == 2);
  CHECK(actor.ids.contains(1));
  CHECK(actor.ids.contains(2));
}

// 原测试文件：serialization_associative_generic_associative_traits_work_without_type_registration_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - generic associative traits work without type registration",
          "[serialization]") {
  auto [plans, type] = single_field_plans<custom_map_actor, &custom_map_actor::labels>(
      caors::guid::literal("73558211-5f49-477c-a23f-316ee04eecef"), "labels");
  const auto plan = plans.find(type).value();

  custom_map_actor actor{};
  actor.labels.values.emplace(6, caors::containers::string{"six"});

  const auto json = caors::serialization::json::encode(plan, actor);
  REQUIRE(json);
  CHECK(*json == R"({"labels":[[6,"six"]]})");

  caors::containers::vector<caors::data::map_entry> entries;
  entries.push_back(caors::data::map_entry{
      caors::data::value(std::int64_t{10}),
      caors::data::value(std::string_view{"ten"}),
  });

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "labels",
      caors::data::value::map(entries).value(),
  });

  custom_map_actor decoded{};
  const auto dom_value = caors::data::value::record(type.guid(), members).value();
  const auto result = plan.restore_into(caors::meta::make_any_ref(type, decoded), dom_value);

  REQUIRE(result.succeeded());
  REQUIRE(decoded.labels.values.size() == 1);
  CHECK(decoded.labels.values.at(10) == "ten");
}

// 原测试文件：serialization_associative_hash_set_reader_rejects_duplicate_elements_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - hash set reader rejects duplicate elements", "[serialization]") {
  auto [plans, type] = single_field_plans<set_actor, &set_actor::ids>(
      caors::guid::literal("ea810e9b-07eb-5281-9e2b-e4d471f779ed"), "ids");
  const auto plan = plans.find(type).value();

  set_actor actor{};
  actor.ids.insert(7);
  const auto result =
      caors::serialization::json::restore_into(plan, actor, R"({"ids":[[1,null],[1,null]]})");
  REQUIRE_FALSE(result);
  CHECK(result.error().cause == caors::errc::invalid_argument);
  REQUIRE(actor.ids.size() == 1);
  CHECK(actor.ids.contains(7));
}

// 原测试文件：serialization_associative_roundtrips_std_map_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std map fields", "[serialization]") {
  auto [plans, type] = single_field_plans<ordered_map_actor, &ordered_map_actor::labels>(
      caors::guid::literal("d39531b7-8c9e-52ca-ba66-45c5e20db160"), "labels");
  const auto plan = plans.find(type).value();

  ordered_map_actor actor{};
  actor.labels.emplace(2, caors::containers::string{"two"});
  actor.labels.emplace(1, caors::containers::string{"one"});

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"labels":[[1,"one"],[2,"two"]]})");

  ordered_map_actor decoded{};
  const auto result = caors::serialization::json::restore_into(
      plan, decoded, R"({"labels":[[3,"three"],[4,"four"]]})");

  REQUIRE(result.succeeded());
  REQUIRE(decoded.labels.size() == 2);
  CHECK(decoded.labels.at(3) == "three");
  CHECK(decoded.labels.at(4) == "four");
}

// 原测试文件：serialization_associative_roundtrips_std_set_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std set fields", "[serialization]") {
  auto [plans, type] = single_field_plans<ordered_set_actor, &ordered_set_actor::ids>(
      caors::guid::literal("f470a82e-de0d-51af-975d-973a29a5fe0b"), "ids");
  const auto plan = plans.find(type).value();

  ordered_set_actor actor{};
  actor.ids.emplace(3);
  actor.ids.emplace(1);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"ids":[[1,null],[3,null]]})");

  ordered_set_actor decoded{};
  const auto result =
      caors::serialization::json::restore_into(plan, decoded, R"({"ids":[[2,null],[4,null]]})");

  REQUIRE(result.succeeded());
  REQUIRE(decoded.ids.size() == 2);
  CHECK(decoded.ids.contains(2));
  CHECK(decoded.ids.contains(4));
}

// 原测试文件：serialization_associative_serializes_hash_map_fields_as_dictionaries_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes hash map fields as dictionaries", "[serialization]") {
  auto [plans, type] = single_field_plans<map_actor, &map_actor::labels>(
      caors::guid::literal("2d9a6dca-30f4-52ab-959a-44d9c8fc03b0"), "labels");
  const auto plan = plans.find(type).value();

  map_actor actor{};
  actor.labels.emplace(7, caors::containers::string{"seven"});

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"labels":[[7,"seven"]]})");

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value.succeeded());
  const caors::data::record_field* labels = value->find_field("labels");
  REQUIRE(labels != nullptr);
  REQUIRE(labels->content.as_map());
  REQUIRE(labels->content.as_map()->entries.size() == 1);
  CHECK(*labels->content.as_map()->entries[0].key.get_if<std::int64_t>() == 7);
  CHECK(*labels->content.as_map()->entries[0].content.as_string() == "seven");
}

// 原测试文件：serialization_associative_serializes_hash_set_fields_as_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes hash set fields as arrays", "[serialization]") {
  auto [plans, type] = single_field_plans<set_actor, &set_actor::ids>(
      caors::guid::literal("ea810e9b-07eb-5281-9e2b-e4d471f779ed"), "ids");
  const auto plan = plans.find(type).value();

  set_actor actor{};
  actor.ids.emplace(7);

  const auto text = caors::serialization::json::encode(plan, actor);
  REQUIRE(text);
  CHECK(*text == R"({"ids":[[7,null]]})");

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value.succeeded());
  const caors::data::record_field* ids = value->find_field("ids");
  REQUIRE(ids != nullptr);
  REQUIRE(ids->content.as_map());
  REQUIRE(ids->content.as_map()->entries.size() == 1);
  CHECK(*ids->content.as_map()->entries[0].key.get_if<std::int64_t>() == 7);
}

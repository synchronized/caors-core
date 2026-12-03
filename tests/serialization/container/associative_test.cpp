// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_associative_deserializes_hash_map_fields_from_dictionaries_test.cpp

#include "caors/serialization/error.h"
#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash map fields from dictionaries", "[serialization]") {
  require_serializable_property_type<map_actor>("caors.test.serialization.map_actor", "labels",
                                                &map_actor::labels);

  caors::vector<caors::core::map_entry> entries;
  entries.push_back(caors::core::map_entry{
      caors::core::value(std::int64_t{1}),
      caors::core::value(std::string_view{"one"}),
  });
  entries.push_back(caors::core::map_entry{
      caors::core::value(std::int64_t{2}),
      caors::core::value(std::string_view{"two"}),
  });

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "labels",
      caors::core::value::map(entries).value(),
  });

  map_actor actor{};
  const caors::error result =
      caors::read_value_from(actor, caors::core::value::record({}, members).value());

  REQUIRE(result.succeeded());
  REQUIRE(actor.labels.size() == 2);
  CHECK(actor.labels.at(1) == "one");
  CHECK(actor.labels.at(2) == "two");
}

// 原测试文件：serialization_associative_deserializes_hash_map_fields_from_pair_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash map fields from pair arrays", "[serialization]") {
  require_serializable_property_type<map_actor>("caors.test.serialization.map_actor", "labels",
                                                &map_actor::labels);

  const caors::serialization::value_result parsed =
      caors::serialization::parse_json(R"({"labels":[[3,"three"]]})");
  REQUIRE(parsed.succeeded());

  map_actor actor{};
  const caors::error result = caors::read_value_from(actor, parsed.value());

  REQUIRE(result.succeeded());
  REQUIRE(actor.labels.size() == 1);
  CHECK(actor.labels.at(3) == "three");
}

// 原测试文件：serialization_associative_deserializes_hash_set_fields_from_arrays_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes hash set fields from arrays", "[serialization]") {
  require_serializable_property_type<set_actor>("caors.test.serialization.set_actor", "ids",
                                                &set_actor::ids);

  caors::vector<caors::core::sequence_element> ids;
  ids.push_back({{}, caors::core::value(std::int64_t{1})});
  ids.push_back({{}, caors::core::value(std::int64_t{2})});

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "ids",
      caors::core::value::sequence(caors::core::sequence_mode::positional, ids).value(),
  });

  set_actor actor{};
  const caors::error result =
      caors::read_value_from(actor, caors::core::value::record({}, members).value());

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
  require_serializable_property_type<custom_map_actor>("caors.test.serialization.custom_map_actor",
                                                       "labels", &custom_map_actor::labels);

  custom_map_actor actor{};
  actor.labels.values.emplace(6, caors::string{"six"});

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"labels":[[6,"six"]]})");

  caors::vector<caors::core::map_entry> entries;
  entries.push_back(caors::core::map_entry{
      caors::core::value(std::int64_t{10}),
      caors::core::value(std::string_view{"ten"}),
  });

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "labels",
      caors::core::value::map(entries).value(),
  });

  custom_map_actor decoded{};
  const caors::error result =
      caors::read_value_from(decoded, caors::core::value::record({}, members).value());

  REQUIRE(result.succeeded());
  REQUIRE(decoded.labels.values.size() == 1);
  CHECK(decoded.labels.values.at(10) == "ten");
}

// 原测试文件：serialization_associative_hash_set_reader_rejects_duplicate_elements_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - hash set reader rejects duplicate elements", "[serialization]") {
  require_serializable_property_type<set_actor>("caors.test.serialization.set_actor", "ids",
                                                &set_actor::ids);

  caors::vector<caors::core::sequence_element> ids;
  ids.push_back({{}, caors::core::value(std::int64_t{1})});
  ids.push_back({{}, caors::core::value(std::int64_t{1})});

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "ids",
      caors::core::value::sequence(caors::core::sequence_mode::positional, ids).value(),
  });

  set_actor actor{};
  const caors::error result =
      caors::read_value_from(actor, caors::core::value::record({}, members).value());

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::already_exists);
}

// 原测试文件：serialization_associative_roundtrips_std_map_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std map fields", "[serialization]") {
  require_serializable_property_type<ordered_map_actor>(
      "caors.test.serialization.ordered_map_actor", "labels", &ordered_map_actor::labels);

  ordered_map_actor actor{};
  actor.labels.emplace(2, caors::string{"two"});
  actor.labels.emplace(1, caors::string{"one"});

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"labels":[[1,"one"],[2,"two"]]})");

  ordered_map_actor decoded{};
  caors::serialization::json_reader input{R"({"labels":[[3,"three"],[4,"four"]]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  REQUIRE(decoded.labels.size() == 2);
  CHECK(decoded.labels.at(3) == "three");
  CHECK(decoded.labels.at(4) == "four");
}

// 原测试文件：serialization_associative_roundtrips_std_set_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std set fields", "[serialization]") {
  require_serializable_property_type<ordered_set_actor>(
      "caors.test.serialization.ordered_set_actor", "ids", &ordered_set_actor::ids);

  ordered_set_actor actor{};
  actor.ids.emplace(3);
  actor.ids.emplace(1);

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"ids":[1,3]})");

  ordered_set_actor decoded{};
  caors::serialization::json_reader input{R"({"ids":[2,4]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  REQUIRE(decoded.ids.size() == 2);
  CHECK(decoded.ids.contains(2));
  CHECK(decoded.ids.contains(4));
}

// 原测试文件：serialization_associative_serializes_hash_map_fields_as_dictionaries_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes hash map fields as dictionaries", "[serialization]") {
  require_serializable_property_type<map_actor>("caors.test.serialization.map_actor", "labels",
                                                &map_actor::labels);

  map_actor actor{};
  actor.labels.emplace(7, caors::string{"seven"});

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"labels":[[7,"seven"]]})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* labels = value->find_field("labels");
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
  require_serializable_property_type<set_actor>("caors.test.serialization.set_actor", "ids",
                                                &set_actor::ids);

  set_actor actor{};
  actor.ids.emplace(7);

  const caors::serialization::serialization_text_result text = caors::serialization::to_text(actor);
  REQUIRE(text.succeeded());
  CHECK(text.value() == R"({"ids":[7]})");

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* ids = value->find_field("ids");
  REQUIRE(ids != nullptr);
  REQUIRE(ids->content.as_sequence());
  REQUIRE(ids->content.as_sequence()->elements.size() == 1);
  CHECK(*ids->content.as_sequence()->elements[0].content.get_if<std::int64_t>() == 7);
}

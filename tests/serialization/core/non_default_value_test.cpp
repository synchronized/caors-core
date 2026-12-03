// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_non_default_value_rejects_empty_non_default_constructible_unique_pointers_test.cpp

#include "caors/serialization/error.h"
#include "legacy_field_test_support.h"
#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects empty non default constructible unique pointers",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_type);
  CHECK(actor.value == nullptr);
}

TEST_CASE("serialization - constructs empty non default unique pointers with context strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};
  caors::serialization::context context = non_default_construction_context();

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.value != nullptr);
  CHECK(actor.value->value == 7);
}

TEST_CASE("serialization - rejects empty non default optional values without construction strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_optional_actor actor{};

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_type);
  CHECK_FALSE(actor.value.has_value());
}

TEST_CASE("serialization - constructs empty non default optional values with context strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_optional_actor actor{};
  caors::serialization::context context = non_default_construction_context();

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.value.has_value());
  CHECK(actor.value->value == 7);
}

TEST_CASE("serialization - destroys constructed values when wrapper takeover fails",
          "[serialization]") {
  require_failing_takeover_actor_metadata();
  takeover_rollback_value::reset_counts();

  failing_takeover_actor actor{};
  caors::serialization::context context = takeover_rollback_construction_context();

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_field);
  CHECK(actor.value.value == nullptr);
  CHECK(takeover_rollback_value::constructed_count == 1);
  CHECK(takeover_rollback_value::destroyed_count == 1);
}

// 原测试文件：serialization_non_default_value_rejects_non_default_constructible_sequence_elements_test.cpp

#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects non default constructible sequence elements",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_vector_actor actor{};
  actor.values.emplace_back(1);

  caors::serialization::text_writer text_output;
  REQUIRE(write_legacy_fields({}, actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"values":[{"value":1}]})");

  caors::serialization::json_reader input{R"({"values":[{"value":7}]})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_type);
  REQUIRE(actor.values.size() == 1);
  CHECK(actor.values[0].value == 1);
}

TEST_CASE("serialization - constructs non default sequence elements with context strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_vector_actor actor{};
  actor.values.emplace_back(1);
  caors::serialization::context context = non_default_construction_context();

  caors::serialization::json_reader input{R"({"values":[{"value":7}]})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.values.size() == 1);
  CHECK(actor.values[0].value == 7);
}

// 原测试文件：serialization_non_default_value_rejects_switching_to_non_default_constructible_variant_alternatives_test.cpp

#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects switching to non default constructible variant alternatives",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_variant_actor actor{};
  actor.value = 3;

  caors::serialization::json_reader input{R"({"value":[1,{"value":7}]})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_type);
  REQUIRE(std::holds_alternative<int>(actor.value));
  CHECK(std::get<int>(actor.value) == 3);
}

TEST_CASE("serialization - constructs non default variant alternatives with context strategy",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_variant_actor actor{};
  actor.value = 3;
  caors::serialization::context context = non_default_construction_context();

  caors::serialization::json_reader input{R"({"value":[1,{"value":7}]})"};
  const caors::error result = read_legacy_fields(context, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(std::holds_alternative<non_default_value>(actor.value));
  CHECK(std::get<non_default_value>(actor.value).value == 7);
}

// 原测试文件：serialization_non_default_value_updates_existing_non_default_constructible_unique_pointers_test.cpp

#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - updates existing non default constructible unique pointers",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_unique_ptr_actor actor{};
  actor.value = std::make_unique<non_default_value>(1);

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.value != nullptr);
  CHECK(actor.value->value == 7);
}

// 原测试文件：serialization_non_default_value_updates_existing_non_default_constructible_variant_alternatives_test.cpp

#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - updates existing non default constructible variant alternatives",
          "[serialization]") {
  require_non_default_value_metadata();

  non_default_variant_actor actor{};
  actor.value.emplace<1>(1);

  caors::serialization::json_reader input{R"({"value":[1,{"value":7}]})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(std::holds_alternative<non_default_value>(actor.value));
  CHECK(std::get<non_default_value>(actor.value).value == 7);
}

// 原测试文件：serialization_non_default_value_updates_non_default_constructible_direct_fields_test.cpp

#include "serialization_test_support.h"

#include <memory>
#include <variant>

using namespace caors::tests::serialization;

TEST_CASE("serialization - updates non default constructible direct fields", "[serialization]") {
  require_non_default_value_metadata();

  non_default_field_actor actor{non_default_value{1}};

  caors::serialization::text_writer text_output;
  REQUIRE(write_legacy_fields({}, actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"value":{"value":1}})");

  caors::serialization::json_reader input{R"({"value":{"value":7}})"};
  const caors::error result = read_legacy_fields({}, actor, input);

  REQUIRE(result.succeeded());
  CHECK(actor.value.value == 7);
}

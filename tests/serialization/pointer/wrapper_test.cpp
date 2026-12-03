// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_pointer_wrapper_deserializes_non_null_values_into_empty_wrappers_test.cpp

#include "caors/serialization/error.h"
#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes non-null values into empty wrappers", "[serialization]") {
  require_pointer_actor_metadata();

  int raw = 0;
  nested_stats stats{};
  pointer_actor actor{};
  actor.raw = &raw;
  actor.stats = &stats;

  caors::serialization::json_reader input{
      R"({"raw":70,"shared":80,"unique":90,"optional":100,"stats":{"level":4,"score":5.5}})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.succeeded());
  CHECK(actor.raw == &raw);
  REQUIRE(actor.shared != nullptr);
  REQUIRE(actor.unique != nullptr);
  REQUIRE(actor.optional.has_value());
  CHECK(actor.stats == &stats);
  CHECK(raw == 70);
  CHECK(*actor.shared == 80);
  CHECK(*actor.unique == 90);
  CHECK(*actor.optional == 100);
  CHECK(stats.level == 4);
  CHECK(stats.score == Catch::Approx(5.5));
}

// 原测试文件：serialization_pointer_wrapper_deserializes_null_pointer_and_wrapper_fields_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes null pointer and wrapper fields", "[serialization]") {
  require_pointer_actor_metadata();

  int raw = 1;
  nested_stats stats{1, 2.0F};
  pointer_actor actor{};
  actor.raw = &raw;
  actor.shared = std::make_shared<int>(8);
  actor.unique = std::make_unique<int>(9);
  actor.optional = 10;
  actor.stats = &stats;

  caors::serialization::json_reader input{
      R"({"raw":null,"shared":null,"unique":null,"optional":null,"stats":null})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.succeeded());
  CHECK(actor.raw == nullptr);
  CHECK(actor.shared == nullptr);
  CHECK(actor.unique == nullptr);
  CHECK_FALSE(actor.optional.has_value());
  CHECK(actor.stats == nullptr);
}

// 原测试文件：serialization_pointer_wrapper_deserializes_pointer_and_wrapper_fields_into_existing_values_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - deserializes pointer and wrapper fields into existing values",
          "[serialization]") {
  require_pointer_actor_metadata();

  caors::vector<caors::core::record_field> stats_members;
  stats_members.push_back(caors::core::record_field{
      "level",
      caors::core::value(std::int64_t{4}),
  });
  stats_members.push_back(caors::core::record_field{
      "score",
      caors::core::value(5.5),
  });

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "raw",
      caors::core::value(std::int64_t{70}),
  });
  members.push_back(caors::core::record_field{
      "shared",
      caors::core::value(std::int64_t{80}),
  });
  members.push_back(caors::core::record_field{
      "unique",
      caors::core::value(std::int64_t{90}),
  });
  members.push_back(caors::core::record_field{
      "optional",
      caors::core::value(std::int64_t{100}),
  });
  members.push_back(caors::core::record_field{
      "stats",
      caors::core::value::record({}, stats_members).value(),
  });

  int raw = 0;
  nested_stats stats{};
  pointer_actor actor{};
  actor.raw = &raw;
  actor.shared = std::make_shared<int>(0);
  actor.unique = std::make_unique<int>(0);
  actor.optional = 0;
  actor.stats = &stats;

  const int* raw_address = actor.raw;
  const int* shared_address = actor.shared.get();
  const int* unique_address = actor.unique.get();
  nested_stats* stats_address = actor.stats;

  const auto dom_value = caors::core::value::record({}, members).value();
  caors::serialization::field_value_reader dom_reader{dom_value};
  const caors::error result = caors::deserialize(actor, dom_reader);

  REQUIRE(result.succeeded());
  CHECK(actor.raw == raw_address);
  CHECK(actor.shared.get() == shared_address);
  CHECK(actor.unique.get() == unique_address);
  CHECK(actor.stats == stats_address);
  CHECK(raw == 70);
  CHECK(*actor.shared == 80);
  CHECK(*actor.unique == 90);
  REQUIRE(actor.optional.has_value());
  CHECK(*actor.optional == 100);
  CHECK(stats.level == 4);
  CHECK(stats.score == Catch::Approx(5.5));
}

// 原测试文件：serialization_pointer_wrapper_rejects_non_null_values_for_empty_raw_pointers_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects non-null values for empty raw pointers", "[serialization]") {
  require_pointer_actor_metadata();

  pointer_actor actor{};

  caors::serialization::json_reader input{
      R"({"raw":70,"shared":80,"unique":90,"optional":100,"stats":{"level":4,"score":5.5}})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_field);
  CHECK(actor.raw == nullptr);
  CHECK(actor.shared == nullptr);
  CHECK(actor.unique == nullptr);
  CHECK_FALSE(actor.optional.has_value());
  CHECK(actor.stats == nullptr);
}

// 原测试文件：serialization_pointer_wrapper_rejects_null_reference_wrapper_fields_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - rejects null reference wrapper fields", "[serialization]") {
  require_reference_wrapper_actor_metadata();

  reference_wrapper_actor actor{7};
  caors::serialization::json_reader input{R"({"value":null})"};
  const caors::error result = caors::deserialize(actor, input);

  CHECK(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::invalid_field);
  CHECK(actor.storage == 7);
}

// 原测试文件：serialization_pointer_wrapper_serializes_and_deserializes_reference_wrapper_fields_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes and deserializes reference wrapper fields",
          "[serialization]") {
  require_reference_wrapper_actor_metadata();

  reference_wrapper_actor actor{7};

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"value":7})");

  caors::serialization::json_reader input{R"({"value":11})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.succeeded());
  CHECK(&actor.value.get() == &actor.storage);
  CHECK(actor.storage == 11);
}

// 原测试文件：serialization_pointer_wrapper_serializes_empty_pointer_and_wrapper_fields_as_null_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes empty pointer and wrapper fields as null",
          "[serialization]") {
  require_pointer_actor_metadata();

  pointer_actor actor{};

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() ==
        R"({"raw":null,"shared":null,"unique":null,"optional":null,"stats":null})");

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());

  const caors::core::record_field* raw = value->find_field("raw");
  const caors::core::record_field* shared = value->find_field("shared");
  const caors::core::record_field* unique = value->find_field("unique");
  const caors::core::record_field* optional = value->find_field("optional");
  const caors::core::record_field* stats = value->find_field("stats");
  REQUIRE(raw != nullptr);
  REQUIRE(shared != nullptr);
  REQUIRE(unique != nullptr);
  REQUIRE(optional != nullptr);
  REQUIRE(stats != nullptr);
  CHECK(raw->content.kind() == caors::core::value_kind::null);
  CHECK(shared->content.kind() == caors::core::value_kind::null);
  CHECK(unique->content.kind() == caors::core::value_kind::null);
  CHECK(optional->content.kind() == caors::core::value_kind::null);
  CHECK(stats->content.kind() == caors::core::value_kind::null);
}

// 原测试文件：serialization_pointer_wrapper_serializes_pointer_and_wrapper_fields_as_inline_values_test.cpp

#include "serialization_test_support.h"

#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes pointer and wrapper fields as inline values",
          "[serialization]") {
  require_pointer_actor_metadata();

  int raw = 7;
  nested_stats stats{2, 3.5F};
  pointer_actor actor{};
  actor.raw = &raw;
  actor.shared = std::make_shared<int>(8);
  actor.unique = std::make_unique<int>(9);
  actor.optional = 10;
  actor.stats = &stats;

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() ==
        R"({"raw":7,"shared":8,"unique":9,"optional":10,"stats":{"level":2,"score":3.5}})");

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* shared = value->find_field("shared");
  REQUIRE(shared != nullptr);
  CHECK(*shared->content.get_if<std::int64_t>() == 8);

  const caors::core::record_field* nested = value->find_field("stats");
  REQUIRE(nested != nullptr);
  REQUIRE(nested->content.as_record());
  const caors::core::record_field* level = nested->content.find_field("level");
  REQUIRE(level != nullptr);
  CHECK(*level->content.get_if<std::int64_t>() == 2);
}

TEST_CASE("serialization - expands nested inline wrapper values", "[serialization]") {
  require_multi_wrapper_actor_metadata();

  multi_wrapper_actor actor{};
  actor.nested_optional.emplace(std::optional<int>{12});
  actor.shared_optional = std::make_shared<std::optional<int>>(34);

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"nested_optional":12,"shared_optional":34})");

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* nested = value->find_field("nested_optional");
  const caors::core::record_field* shared = value->find_field("shared_optional");
  REQUIRE(nested != nullptr);
  REQUIRE(shared != nullptr);
  CHECK(*nested->content.get_if<std::int64_t>() == 12);
  CHECK(*shared->content.get_if<std::int64_t>() == 34);
}

TEST_CASE("serialization - deserializes nested inline wrapper values", "[serialization]") {
  require_multi_wrapper_actor_metadata();

  multi_wrapper_actor actor{};

  caors::serialization::json_reader input{R"({"nested_optional":56,"shared_optional":78})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.succeeded());
  REQUIRE(actor.nested_optional.has_value());
  REQUIRE(actor.nested_optional->has_value());
  CHECK(**actor.nested_optional == 56);
  REQUIRE(actor.shared_optional != nullptr);
  REQUIRE(actor.shared_optional->has_value());
  CHECK(**actor.shared_optional == 78);
}

TEST_CASE("serialization - resets outer nested inline wrappers from null", "[serialization]") {
  require_multi_wrapper_actor_metadata();

  multi_wrapper_actor actor{};
  actor.nested_optional.emplace(std::optional<int>{12});
  actor.shared_optional = std::make_shared<std::optional<int>>(34);

  caors::serialization::json_reader input{R"({"nested_optional":null,"shared_optional":null})"};
  const caors::error result = caors::deserialize(actor, input);

  REQUIRE(result.succeeded());
  CHECK_FALSE(actor.nested_optional.has_value());
  CHECK(actor.shared_optional == nullptr);
}

TEST_CASE("serialization - stops raw pointer inline recursion at configured depth",
          "[serialization]") {
  require_recursive_node_metadata();

  recursive_node node{1, nullptr};
  node.next = &node;

  caors::serialization::context context{};
  context.config.limits.max_depth = 2;

  caors::serialization::text_writer text_output;
  const auto status = caors::serialize(context, node, text_output);

  REQUIRE(status.failed());
  CHECK(status.code().category() == caors::serialization::error_category());
  CHECK(status == caors::serialization::errc::recursion_limit);
}

TEST_CASE("serialization - stops wrapper inline recursion at configured depth", "[serialization]") {
  require_recursive_shared_node_metadata();

  auto node = std::make_shared<recursive_shared_node>();
  node->value = 1;
  node->next = node;

  caors::serialization::context context{};
  context.config.limits.max_depth = 2;

  caors::serialization::text_writer text_output;
  const auto status = caors::serialize(context, *node, text_output);

  node->next.reset();

  REQUIRE(status.failed());
  CHECK(status.code().category() == caors::serialization::error_category());
  CHECK(status == caors::serialization::errc::recursion_limit);
}

TEST_CASE("serialization - stops raw pointer deserialization recursion at configured depth",
          "[serialization]") {
  require_recursive_node_metadata();

  recursive_node root{};
  recursive_node child{};
  recursive_node grandchild{};
  root.next = &child;
  child.next = &grandchild;

  caors::serialization::context context{};
  context.config.limits.max_depth = 2;

  caors::serialization::json_reader input{
      R"({"value":1,"next":{"value":2,"next":{"value":3,"next":null}}})"};
  const caors::error result = caors::deserialize(context, root, input);

  REQUIRE(result.failed());
  CHECK(result.code().category() == caors::serialization::error_category());
  CHECK(result == caors::serialization::errc::recursion_limit);
}

TEST_CASE("serialization - can disable inline recursion depth limit", "[serialization]") {
  require_recursive_node_metadata();

  recursive_node child{2, nullptr};
  recursive_node root{1, &child};

  caors::serialization::context context{};
  context.config.limits.max_depth = 0;

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(context, root, text_output).succeeded());
  CHECK(text_output.text() == R"({"value":1,"next":{"value":2,"next":null}})");
}

TEST_CASE("嵌套 Optional 的载荷失败时保持空状态", "[serialization]") {
  require_multi_wrapper_actor_metadata();
  multi_wrapper_actor actor{};
  caors::serialization::json_reader actor_input{
      R"({"nested_optional":"invalid","shared_optional":null})"};
  REQUIRE(caors::deserialize(actor, actor_input).failed());
  CHECK_FALSE(actor.nested_optional.has_value());

  actor.nested_optional.emplace();
  auto invalid =
      caors::serialization::parse_json(R"({"nested_optional":"invalid","shared_optional":null})");
  REQUIRE(invalid);
  caors::serialization::field_value_reader dom_reader{*invalid};
  REQUIRE(caors::deserialize(actor, dom_reader).failed());
  REQUIRE(actor.nested_optional.has_value());
  CHECK_FALSE(actor.nested_optional->has_value());

  caors::serialization::json_reader next_input{R"({"nested_optional":17,"shared_optional":null})"};
  REQUIRE(caors::deserialize(actor, next_input).succeeded());
  REQUIRE(actor.nested_optional->has_value());
  CHECK(**actor.nested_optional == 17);
}

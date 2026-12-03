// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_tuple_variant_rejects_std_pair_length_mismatch_test.cpp

#include "caors/serialization/error.h"
#include "serialization_test_support.h"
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

TEST_CASE("serialization - roundtrips std pair fields", "[serialization]") {
  require_positional_codec<decltype(pair_actor::entry)>();
  require_serializable_property_type<pair_actor>("caors.test.serialization.pair_actor", "entry",
                                                 &pair_actor::entry);

  pair_actor actor{{7, caors::string{"seven"}}};

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"entry":[7,"seven"]})");

  pair_actor decoded{};
  caors::serialization::json_reader input{R"({"entry":[9,"nine"]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  CHECK(decoded.entry.first == 9);
  CHECK(decoded.entry.second == "nine");

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* entry = value->find_field("entry");
  REQUIRE(entry != nullptr);
  REQUIRE(entry->content.as_sequence());
  REQUIRE(entry->content.as_sequence()->elements.size() == 2);
  CHECK(*entry->content.as_sequence()->elements[0].content.get_if<std::int64_t>() == 7);
  CHECK(*entry->content.as_sequence()->elements[1].content.as_string() == "seven");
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

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* entry = value->find_field("entry");
  REQUIRE(entry != nullptr);
  REQUIRE(entry->content.as_sequence());
  REQUIRE(entry->content.as_sequence()->elements.size() == 3);
  CHECK(*entry->content.as_sequence()->elements[0].content.get_if<std::int64_t>() == 7);
  CHECK(*entry->content.as_sequence()->elements[1].content.as_string() == "seven");
  CHECK(*entry->content.as_sequence()->elements[2].content.get_if<double>() == 1.5);
}

// 原测试文件：serialization_tuple_variant_roundtrips_std_variant_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - roundtrips std variant fields", "[serialization]") {
  require_serializable_property_type<variant_actor>("caors.test.serialization.variant_actor",
                                                    "entry", &variant_actor::entry);

  variant_actor actor{};
  actor.entry = caors::string{"seven"};

  caors::serialization::text_writer text_output;
  REQUIRE(caors::serialize(actor, text_output).succeeded());
  CHECK(text_output.text() == R"({"entry":[1,"seven"]})");

  variant_actor decoded{};
  caors::serialization::json_reader input{R"({"entry":[2,2.5]})"};
  const caors::error result = caors::deserialize(decoded, input);

  REQUIRE(result.succeeded());
  REQUIRE(std::holds_alternative<float>(decoded.entry));
  CHECK(std::get<float>(decoded.entry) == 2.5F);

  const caors::serialization::value_result value =
      caors::to_value(caors::serialization::context{}, actor);
  REQUIRE(value.succeeded());
  const caors::core::record_field* entry = value->find_field("entry");
  REQUIRE(entry != nullptr);
  REQUIRE(entry->content.as_sequence());
  REQUIRE(entry->content.as_sequence()->elements.size() == 2);
  CHECK(*entry->content.as_sequence()->elements[0].content.get_if<std::uint64_t>() == 1U);
  CHECK(*entry->content.as_sequence()->elements[1].content.as_string() == "seven");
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
  auto dom = caors::to_value(caors::serialization::context{}, actor);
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
  const auto missing_dom = caors::to_value(context, actor);
  REQUIRE_FALSE(missing_dom);
  CHECK(missing_dom.error() == caors::serialization::errc::unsupported);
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
  REQUIRE(caors::to_value(context, actor));
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_write_builds_variant_from_reflected_object_test.cpp

#include "immutable_value_test_support.h"

#include "caors/serialization/error.h"
#include "serialization_test_support.h"

#include "caors/serialization/json_writer.h"

#include <string>

using namespace caors::tests::serialization;

namespace {

struct scalar_text_actor {
  std::string standard_name{};
  caors::string owned_name{};
  caors::string_name token{};
};

void require_scalar_text_actor_metadata() {
  REQUIRE(registration_result_ok(
      caors::registration::type_<scalar_text_actor>("caors.test.serialization.scalar_text_actor")
          .meta()
          .property("standard_name", &scalar_text_actor::standard_name)
          .property("owned_name", &scalar_text_actor::owned_name)
          .property("token", &scalar_text_actor::token)
          .serialization()
          .commit()));
}

} // namespace

TEST_CASE("serialization - builds variant from reflected object", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<dom_actor>("caors.test.serialization.dom_actor")
          .meta()
          .property("id", &dom_actor::id)
          .serialization()
          .field("id", "actor_id", false, 7)
          .commit()));

  const dom_actor actor{42};
  const caors::serialization::value_result result = caors::to_value(actor);

  REQUIRE(result.succeeded());
  CHECK(result->kind() == caors::core::value_kind::record);
  REQUIRE(result->as_record()->fields.size() == 1);
  CHECK(result->as_record()->fields[0].name == "actor_id");
  CHECK(result->as_record()->fields[0].content.kind() == caors::core::value_kind::int64);
  CHECK(*result->as_record()->fields[0].content.get_if<std::int64_t>() == 42);
}

namespace {
struct prefix_field {
  int sentinel = 31;
};
struct base_field {
  int number = 7;
};
struct inherited_record : prefix_field, base_field {};
} // namespace

TEST_CASE("序列化继承字段时使用非首基类的地址", "[serialization]") {
  REQUIRE_FALSE(caors::registration::type_<base_field>("test.serialization.member.base")
                    .meta()
                    .property("number", &base_field::number)
                    .commit());
  REQUIRE_FALSE(caors::registration::type_<inherited_record>("test.serialization.member.derived")
                    .parent<base_field>()
                    .serialization()
                    .field("number")
                    .commit());
  inherited_record object;
  auto value = caors::to_value(object);
  REQUIRE(value);
  const auto* number = test_field_value(*value, "number");
  REQUIRE(number);
  CHECK(*number->get_if<std::int64_t>() == 7);
  REQUIRE_FALSE(caors::read_json_from(object, R"({"number":19})"));
  CHECK(object.number == 19);
  CHECK(object.sentinel == 31);
}

// 原测试文件：serialization_write_converts_runtime_values_to_variant_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - converts runtime values to variant", "[serialization]") {
  caors::any number = caors::any::from(42);
  caors::serialization::value_result number_result = caors::serialization::to_value(number);
  REQUIRE(number_result.succeeded());
  REQUIRE(number_result->get_if<std::int64_t>());
  CHECK(*number_result->get_if<std::int64_t>() == 42);

  caors::string name = "Ada";
  caors::any_ref name_ref = caors::any_ref::from(name);
  caors::serialization::value_result name_result = caors::serialization::to_value(name_ref);
  REQUIRE(name_result.succeeded());
  REQUIRE(name_result->as_string());
  CHECK(*name_result->as_string() == "Ada");

  caors::string_name token = caors::string_name{"player.actor"};
  caors::serialization::value_result token_result =
      caors::serialization::to_value(caors::any_ref::from(token));
  REQUIRE(token_result.succeeded());
  REQUIRE(token_result->as_string());
  CHECK(*token_result->as_string() == "player.actor");

  const std::optional<caors::guid> id = caors::guid::parse("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  REQUIRE(id.has_value());
  caors::serialization::value_result guid_result =
      caors::serialization::to_value(caors::any::from(*id));
  REQUIRE(guid_result.succeeded());
  REQUIRE(guid_result->as_string());
  CHECK(*guid_result->as_string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");

  caors::serialization::value_result invalid_result =
      caors::serialization::to_value(caors::any_ref{});
  CHECK(invalid_result.failed());
  CHECK(invalid_result.error() == caors::serialization::errc::invalid_argument);
}

TEST_CASE("serialization - scalar strings keep concrete target types", "[serialization]") {
  require_scalar_text_actor_metadata();

  const scalar_text_actor actor{
      std::string{"std"},
      caors::string{"caors"},
      caors::string_name{"token.name"},
  };

  const caors::serialization::value_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  REQUIRE(value->as_record());
  REQUIRE(value->as_record()->fields.size() == 3);
  for (const auto& [field_name, expected] :
       {std::pair{"standard_name", "std"}, std::pair{"owned_name", "caors"},
        std::pair{"token", "token.name"}}) {
    const auto* field = value->find_field(field_name);
    REQUIRE(field);
    REQUIRE(field->content.as_string());
    CHECK(*field->content.as_string() == expected);
  }

  scalar_text_actor decoded{};
  const caors::error status = caors::read_value_from(decoded, *value);
  REQUIRE(status.succeeded());
  CHECK(decoded.standard_name == "std");
  CHECK(decoded.owned_name == "caors");
  CHECK(decoded.token == caors::string_name{"token.name"});
}

// 原测试文件：serialization_write_generic_writer_backend_serializes_fields_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - generic writer backend serializes fields", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<writer_actor>("caors.test.serialization.writer_actor")
          .meta()
          .property("id", &writer_actor::id)
          .serialization()
          .field("id", {}, false, 7)
          .commit()));

  numeric_field_writer writer;
  const writer_actor actor{42};
  const caors::error result = caors::serialize(actor, writer);

  REQUIRE(result.succeeded());
  CHECK(writer.object_open);
  CHECK(writer.object_closed);
  CHECK(writer.last_field_id == 7);
  CHECK(writer.last_i64 == 42);
}

// 原测试文件：serialization_write_json_options_pretty_prints_json_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

namespace {

struct json_options_actor {
  int id = 0;
};

} // namespace

TEST_CASE("serialization - json options can pretty print json", "[serialization]") {
  REQUIRE(registration_result_ok(
      caors::registration::type_<json_options_actor>("caors.test.serialization.json_options_actor")
          .meta()
          .property("id", &json_options_actor::id)
          .serialization()
          .commit()));

  caors::serialization::json_options options{};
  options.pretty = true;
  options.indent = 2;

  const json_options_actor actor{7};
  const caors::serialization::serialization_text_result result = caors::to_json(actor, options);

  REQUIRE(result.succeeded());
  CHECK(*result == "{\n  \"id\": 7\n}");
}

// 原测试文件：serialization_write_serializes_json_to_caller_provided_buffer_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes json to caller provided buffer", "[serialization]") {
  require_serializable_actor_metadata();

  const serializable_actor actor{3, 10.5F, false, "Lin"};
  caors::string output = "previous";
  const caors::error status = caors::serialization::write_json_to(actor, output);

  REQUIRE(status.succeeded());
  CHECK(output == R"({"id":3,"health":10.5,"active":false,"name":"Lin"})");

  output = "previous";
  const caors::error text_status = caors::serialization::write_text_to(actor, output);
  REQUIRE(text_status.succeeded());
  CHECK(output == R"({"id":3,"health":10.5,"active":false,"name":"Lin"})");
}

TEST_CASE("serialization - serializes reflected struct fields to json", "[serialization]") {
  require_serializable_actor_metadata();

  const serializable_actor actor{7, 95.5F, true, "Ada\nLovelace"};
  const caors::serialization::serialization_text_result result = caors::to_json(actor);

  REQUIRE(result.succeeded());
  CHECK(*result == R"({"id":7,"health":95.5,"active":true,"name":"Ada\nLovelace"})");
}

// 原测试文件：serialization_write_serializes_reflected_struct_fields_to_text_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - serializes reflected struct fields to text", "[serialization]") {
  require_serializable_actor_metadata();

  const serializable_actor actor{7, 95.5F, true, "Ada"};
  const caors::serialization::serialization_text_result result =
      caors::serialization::to_text(actor);

  REQUIRE(result.succeeded());
  CHECK(*result == R"({"id":7,"health":95.5,"active":true,"name":"Ada"})");
}

// 原测试文件：serialization_write_value_exposes_checked_accessors_and_helpers_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;


// 原测试文件：serialization_write_writes_intermediate_arrays_and_objects_through_text_writer_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - writes intermediate arrays and objects through text writer",
          "[serialization]") {
  caors::vector<caors::core::sequence_element> items;
  items.push_back({{}, caors::core::value(std::int64_t{1})});
  items.push_back({{}, caors::core::value(std::int64_t{2})});

  caors::vector<caors::core::record_field> members;
  members.push_back(caors::core::record_field{
      "items",
      caors::core::value::sequence(caors::core::sequence_mode::positional, items).value(),
  });

  caors::serialization::text_writer writer;
  const caors::error result =
      caors::serialization::write_value_to(writer, caors::core::value::record({}, members).value());

  REQUIRE(result.succeeded());
  CHECK(writer.text() == R"({"items":[1,2]})");
}

TEST_CASE("serialization - JSON escapes every ASCII control byte", "[serialization]") {
  caors::string control;
  for (unsigned int byte = 0; byte < 0x20U; ++byte) {
    control.push_back(static_cast<char>(byte));
  }

  caors::string encoded;
  caors::serialization::json_writer writer{encoded};
  REQUIRE(writer.write_string(control).succeeded());
  CHECK(encoded.find("\\u0000") != caors::string::npos);
  CHECK(encoded.find("\\u001f") != caors::string::npos);
  for (const unsigned char byte : encoded) {
    CHECK(byte >= 0x20U);
  }

  const auto decoded = caors::serialization::parse_json(encoded);
  REQUIRE(decoded.succeeded());
  REQUIRE(decoded->as_string());
  CHECK(*decoded->as_string() == control);
}

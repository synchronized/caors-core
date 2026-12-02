// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_write_builds_variant_from_reflected_object_test.cpp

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
  const caors::serialization::variant_result result = caors::to_value(actor);

  REQUIRE(result.succeeded());
  CHECK(result->kind() == caors::meta::variant_kind::object);
  REQUIRE(result->as_object().size() == 1);
  CHECK(result->as_object()[0].name == "actor_id");
  CHECK(result->as_object()[0].field_id == 7);
  CHECK(result->as_object()[0].value.kind() == caors::meta::variant_kind::signed_integer);
  CHECK(result->as_object()[0].value.as_i64() == 42);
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
  const auto* number = value->find_member_variant(caors::string_name{"number"});
  REQUIRE(number);
  CHECK(number->as_i64() == 7);
  REQUIRE_FALSE(caors::read_json_from(object, R"({"number":19})"));
  CHECK(object.number == 19);
  CHECK(object.sentinel == 31);
}

// 原测试文件：serialization_write_converts_runtime_values_to_variant_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - converts runtime values to variant", "[serialization]") {
  caors::any number = caors::any::from(42);
  caors::serialization::variant_result number_result = caors::serialization::to_variant(number);
  REQUIRE(number_result.succeeded());
  CHECK(number_result->is_i64());
  REQUIRE(number_result->try_as_i64() != nullptr);
  CHECK(*number_result->try_as_i64() == 42);

  caors::string name = "Ada";
  caors::any_ref name_ref = caors::any_ref::from(name);
  caors::serialization::variant_result name_result = caors::serialization::to_variant(name_ref);
  REQUIRE(name_result.succeeded());
  CHECK(name_result->is_string());
  REQUIRE(name_result->try_as_string() != nullptr);
  CHECK(*name_result->try_as_string() == "Ada");

  caors::string_name token = caors::string_name{"player.actor"};
  caors::serialization::variant_result token_result =
      caors::serialization::to_variant(caors::any_ref::from(token));
  REQUIRE(token_result.succeeded());
  CHECK(token_result->is_string());
  REQUIRE(token_result->try_as_string() != nullptr);
  CHECK(*token_result->try_as_string() == "player.actor");

  const std::optional<caors::guid> id = caors::guid::parse("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  REQUIRE(id.has_value());
  caors::serialization::variant_result guid_result =
      caors::serialization::to_variant(caors::any::from(*id));
  REQUIRE(guid_result.succeeded());
  CHECK(guid_result->is_string());
  REQUIRE(guid_result->try_as_string() != nullptr);
  CHECK(*guid_result->try_as_string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");

  caors::serialization::variant_result invalid_result =
      caors::serialization::to_variant(caors::any_ref{});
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

  const caors::serialization::variant_result value = caors::to_value(actor);
  REQUIRE(value.succeeded());
  REQUIRE(value->is_object());
  REQUIRE(value->as_object().size() == 3);
  CHECK(value->as_object()[0].value.as_string() == "std");
  CHECK(value->as_object()[1].value.as_string() == "caors");
  CHECK(value->as_object()[2].value.as_string() == "token.name");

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

TEST_CASE("serialization - variant exposes checked accessors and helpers", "[serialization]") {
  caors::variant items = caors::variant::array({});
  CHECK(items.is_array());
  CHECK(items.try_as_array() != nullptr);
  CHECK(items.try_as_object() == nullptr);
  CHECK(items.push_back(caors::variant::from(std::int64_t{1})));
  CHECK(items.push_back(caors::variant::from(std::int64_t{2})));
  REQUIRE(items.try_as_array() != nullptr);
  REQUIRE(items.try_as_array()->size() == 2);
  CHECK(items.try_as_array()->at(0).as_i64() == 1);

  caors::variant text = caors::variant::from(std::string_view{"Ada"});
  CHECK(text.is_string());
  REQUIRE(text.try_as_string() != nullptr);
  CHECK(*text.try_as_string() == "Ada");
  CHECK(text.try_as_i64() == nullptr);
  CHECK_FALSE(text.push_back(caors::variant::null()));

  caors::variant object = caors::variant::object({});
  CHECK(object.add_member(caors::string_name{"items"}, 7, std::move(items)));
  CHECK(object.find_member(caors::string_name{"items"}) != nullptr);
  CHECK(object.find_member(7) != nullptr);
  CHECK(object.find_member(caors::string_name{"missing"}) == nullptr);
  CHECK(object.find_member(99) == nullptr);
  CHECK(object.find_member_variant(caors::string_name{"items"}) != nullptr);
  CHECK(object.find_member_variant(7) != nullptr);
  CHECK(object.find_member_variant(caors::string_name{"missing"}) == nullptr);
  CHECK(object.find_member_variant(99) == nullptr);
  REQUIRE(object.find_member(7) != nullptr);
  CHECK(object.find_member(7)->value.is_array());
  REQUIRE(object.find_member_variant(7) != nullptr);
  CHECK(object.find_member_variant(7)->is_array());

  caors::variant* mutable_items = object.find_member_variant(caors::string_name{"items"});
  REQUIRE(mutable_items != nullptr);
  CHECK(mutable_items->push_back(caors::variant::from(std::int64_t{3})));
  CHECK(object.find_member_variant(7)->as_array().size() == 3);
}

// 原测试文件：serialization_write_writes_intermediate_arrays_and_objects_through_text_writer_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("serialization - writes intermediate arrays and objects through text writer",
          "[serialization]") {
  caors::variant::array_type items;
  items.push_back(caors::variant::from(std::int64_t{1}));
  items.push_back(caors::variant::from(std::int64_t{2}));

  caors::variant::object_type members;
  members.push_back(caors::meta::variant_member{
      caors::string_name{"items"},
      1,
      caors::variant::array(std::move(items)),
  });

  caors::serialization::text_writer writer;
  const caors::error result =
      caors::serialization::write_value_to(writer, caors::variant::object(std::move(members)));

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
  REQUIRE(decoded->is_string());
  CHECK(decoded->as_string() == control);
}

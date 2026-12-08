// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_write_builds_variant_from_reflected_object_test.cpp

#include "actor_plan_test_support.h"
#include "caors/serialization/json.h"
#include "caors/serialization/json/field_writer.h"
#include "caors/serialization/messagepack.h"
#include "immutable_value_test_support.h"

#include "caors/serialization/error.h"
#include "serialization_test_support.h"

#include "caors/serialization/json/writer.h"

#include <string>

using namespace caors::tests::serialization;

namespace {

struct scalar_text_actor {
  std::string standard_name{};
  caors::containers::string owned_name{};
  caors::string_name token{};
};

} // namespace

TEST_CASE("冻结计划按字段的持久化名称采集记录", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<dom_actor>(caors::guid::literal("bc2906b4-1ea2-46ff-a399-0dd86236ba94"))
                    .property<&dom_actor::id>("id")(ser::field{.name = "actor_id"})
                    .metadata(ser::record{})
                    .commit());
  auto [plans, type] = record_plans<dom_actor>(types);
  const dom_actor actor{42};
  const auto result = plans.find(type).value().capture(caors::meta::make_any_ref(type, actor));

  REQUIRE(result.succeeded());
  CHECK(result->kind() == caors::data::value_kind::record);
  REQUIRE(result->as_record()->fields.size() == 1);
  CHECK(result->as_record()->fields[0].name == "actor_id");
  CHECK(result->as_record()->fields[0].content.kind() == caors::data::value_kind::int64);
  CHECK(*result->as_record()->fields[0].content.get_if<std::int64_t>() == 42);
}

namespace {
struct prefix_field {
  int sentinel = 31;
};
struct base_field {
  int number = 7;
  int level = 2;
  int get_level() const { return level; }
  void set_level(int value) { level = value; }
};
struct middle_field : base_field {};
struct inherited_record : prefix_field, middle_field {
  int own = 0;
};
} // namespace

TEST_CASE("序列化继承字段时使用非首基类的地址", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<prefix_field>({}).property<&prefix_field::sentinel>("sentinel").commit());
  REQUIRE_FALSE(types.type<base_field>(caors::guid::literal("3e5c8f95-455a-4de7-baf9-2fd3bdac48e5"))
                    .property<&base_field::number>("number")
                    .property<&base_field::get_level, &base_field::set_level>("level")
                    .commit());
  REQUIRE_FALSE(
      types.type<middle_field>(caors::guid::literal("74ec10eb-7865-46ce-83a8-62a8bfb9c0da"))
          .base<base_field>()
          .commit());
  REQUIRE_FALSE(
      types.type<inherited_record>(caors::guid::literal("847e7afa-74a0-44f2-8559-70bc27365534"))
          .base<prefix_field>()
          .base<middle_field>()
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto [plans, type] = record_plans<inherited_record>(types);
  const auto plan = plans.find(type).value();
  inherited_record object;
  auto value = plan.capture(caors::meta::make_any_ref(type, std::as_const(object)));
  REQUIRE(value);
  const auto* sentinel = test_field_value(*value, "sentinel");
  REQUIRE(sentinel);
  CHECK(*sentinel == caors::data::value{31});
  const auto* number = test_field_value(*value, "number");
  REQUIRE(number);
  CHECK(*number == caors::data::value{7});
  const auto* level = test_field_value(*value, "level");
  REQUIRE(level);
  CHECK(*level == caors::data::value{2});
  REQUIRE(caors::serialization::json::restore_into(
      plan, object, R"({"number":19,"level":5,"sentinel":42})"));
  CHECK(object.level == 5);
  CHECK(object.number == 19);
  CHECK(object.sentinel == 42);
}

TEST_CASE("继承字段与本地字段的持久化名称冲突会阻止计划冻结", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(types.type<base_field>(caors::guid::literal("3e5c8f95-455a-4de7-baf9-2fd3bdac48e5"))
                    .property<&base_field::number>("number")
                    .commit());
  REQUIRE_FALSE(types.type<inherited_record>(caors::guid::literal("847e7afa-74a0-44f2-8559-70bc27365534"))
                    .base<base_field>()
                    .property<&inherited_record::own>("own")(ser::field{.name = "number"})
                    .metadata(ser::record{ser::record_policy::all})
                    .commit());
  const auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<inherited_record>(ser::plan_operation::capture));
  const auto rejected = builder.build();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::duplicate_name);
  REQUIRE(rejected.error().path.size() == 1);
  CHECK(rejected.error().path[0] == "number");
}

// 原测试文件：serialization_write_converts_runtime_values_to_variant_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划采集只读借用和拥有型 Any", "[serialization]") {
  namespace ser = caors::serialization;
  const auto registry = caors::meta::registry_builder{}.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<int>(ser::plan_operation::capture));
  REQUIRE_FALSE(builder.add_root<caors::containers::string>(ser::plan_operation::capture));
  REQUIRE_FALSE(builder.add_root<caors::string_name>(ser::plan_operation::capture));
  REQUIRE_FALSE(builder.add_root<caors::guid>(ser::plan_operation::capture));
  const auto plans = builder.build().value();

  const int number = 42;
  const auto integer = registry.resolve<int>();
  const auto owned = caors::any::copy_from_raw(integer, &number);
  const auto integer_plan = plans.find(integer).value();
  const auto captured = integer_plan.capture(owned.borrow());
  REQUIRE(captured);
  CHECK(*captured == caors::data::value{number});

  const caors::containers::string name = "Ada";
  const auto string_type = registry.resolve<caors::containers::string>();
  const auto name_result =
      plans.find(string_type).value().capture(caors::meta::make_any_ref(string_type, name));
  REQUIRE(name_result);
  CHECK(*name_result == caors::data::value::text("Ada").value());

  const caors::containers::string malformed{"\xc2"};
  const auto rejected =
      plans.find(string_type).value().capture(caors::meta::make_any_ref(string_type, malformed));
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::invalid_argument);

  const caors::string_name token{"player.actor"};
  const auto token_type = registry.resolve<caors::string_name>();
  const auto token_result =
      plans.find(token_type).value().capture(caors::meta::make_any_ref(token_type, token));
  REQUIRE(token_result);
  CHECK(*token_result == caors::data::value::text("player.actor").value());

  constexpr auto id = caors::guid::literal("2f6d1f64-7a3a-4db2-9a2d-123456789abc");
  const auto guid_type = registry.resolve<caors::guid>();
  const auto guid_result =
      plans.find(guid_type).value().capture(caors::meta::make_any_ref(guid_type, id));
  REQUIRE(guid_result);
  CHECK(*guid_result == caors::data::value{id});

  const auto invalid = integer_plan.capture({});
  REQUIRE_FALSE(invalid);
  CHECK(invalid.error().cause == ser::errc::invalid_type);
}

TEST_CASE("serialization - scalar strings keep concrete target types", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE_FALSE(
      types.type<scalar_text_actor>(caors::guid::literal("dcd432a6-23cc-4ba7-9ef4-b551279e1cf7"))
          .property<&scalar_text_actor::standard_name>("standard_name")
          .property<&scalar_text_actor::owned_name>("owned_name")
          .property<&scalar_text_actor::token>("token")
          .metadata(ser::record{ser::record_policy::all})
          .commit());
  auto [plans, type] = record_plans<scalar_text_actor>(types);
  const auto plan = plans.find(type).value();

  const scalar_text_actor actor{
      std::string{"std"},
      caors::containers::string{"caors"},
      caors::string_name{"token.name"},
  };

  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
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
  const auto status = plan.restore_into(caors::meta::make_any_ref(type, decoded), *value);
  REQUIRE(status.succeeded());
  CHECK(decoded.standard_name == "std");
  CHECK(decoded.owned_name == "caors");
  CHECK(decoded.token == caors::string_name{"token.name"});
}

TEST_CASE("冻结记录的 MessagePack 使用逻辑字段名作为键", "[serialization]") {
  auto [plans, type] = single_field_plans<writer_actor, &writer_actor::id>(
      caors::guid::literal("915210a0-3950-43ad-86a0-b81aed21e54f"), "id");
  const auto plan = plans.find(type).value();
  const auto bytes = caors::serialization::messagepack::encode(plan, writer_actor{42});
  REQUIRE(bytes);
  const auto logical = caors::serialization::messagepack::parse(bytes->view());
  REQUIRE(logical);
  REQUIRE(logical->find_field("id"));
  writer_actor target{};
  REQUIRE(caors::serialization::messagepack::restore_into(plan, target, bytes->view()));
  CHECK(target.id == 42);
}

// 原测试文件：serialization_write_json_options_pretty_prints_json_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划将格式化 JSON 写入可复用缓冲区", "[serialization]") {
  auto [plans, type] = actor_plans();
  const auto plan = plans.find(type).value();
  const reader_actor actor{3, 10.5F, false, "Lin"};
  caors::containers::string output = "previous";
  caors::serialization::json::writer writer{output, {.pretty = true, .indent = 2}};
  const auto root = caors::meta::make_any_ref(type, actor);
  REQUIRE(plan.write(writer, root));
  const auto first = output;
  CHECK(first.find("\n  \"id\": 3") != caors::containers::string::npos);
  writer.reset();
  REQUIRE(plan.write(writer, root));
  CHECK(output == first);
  reader_actor decoded{};
  REQUIRE(caors::serialization::json::restore_into(plan, decoded, output));
  CHECK(decoded.id == actor.id);
  CHECK(decoded.name == actor.name);
}

TEST_CASE("冻结计划将记录和换行写为普通 JSON", "[serialization]") {
  auto [plans, type] = actor_plans();
  const auto plan = plans.find(type).value();
  const reader_actor actor{7, 95.5F, true, "Ada\nLovelace"};
  const auto result = caors::serialization::json::encode(plan, actor);
  REQUIRE(result);
  CHECK(result->find(R"(Ada\nLovelace)") != caors::containers::string::npos);
  const auto parsed = caors::serialization::json::parse(*result);
  REQUIRE(parsed);
  REQUIRE(parsed->as_record());
  CHECK(parsed->as_record()->fields.size() == 4);
  reader_actor decoded{};
  REQUIRE(caors::serialization::json::restore_into(plan, decoded, *result));
  CHECK(decoded.id == actor.id);
  CHECK(decoded.health == actor.health);
  CHECK(decoded.active == actor.active);
  CHECK(decoded.name == actor.name);
}

// 原测试文件：serialization_write_serializes_reflected_struct_fields_to_text_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("冻结计划生成的 JSON 与调用方缓冲区中的内容一致", "[serialization]") {
  auto [plans, type] = actor_plans();
  const auto plan = plans.find(type).value();
  const reader_actor actor{7, 95.5F, true, "Ada"};
  const auto result = caors::serialization::json::encode(plan, actor);
  REQUIRE(result);
  CHECK(*result == R"({"active":true,"health":95.5,"id":7,"name":"Ada"})");
  caors::containers::string output = "previous";
  caors::serialization::json::writer writer{output};
  REQUIRE(plan.write(writer, caors::meta::make_any_ref(type, actor)));
  CHECK(output == *result);
}

// 原测试文件：serialization_write_value_exposes_checked_accessors_and_helpers_test.cpp

#include "serialization_test_support.h"

using namespace caors::tests::serialization;

TEST_CASE("显式字段描述将数字编号传给自定义后端", "[serialization]") {
  namespace ser = caors::serialization;
  numeric_field_writer numeric;
  ser::field_writer& backend = numeric;
  const ser::field_schema field{caors::string_name{"hp"}, 17};
  REQUIRE_FALSE(backend.begin_object());
  REQUIRE_FALSE(backend.begin_field(field));
  CHECK(numeric.last_field_id == 17);
  REQUIRE_FALSE(backend.end_field());
  REQUIRE_FALSE(backend.end_object());
}

TEST_CASE("普通 JSON 保留匿名记录及其数组的输出形状", "[serialization]") {
  namespace ser = caors::serialization;
  caors::containers::vector<caors::data::sequence_element> items;
  items.push_back({{}, caors::data::value(std::int64_t{1})});
  items.push_back({{}, caors::data::value(std::int64_t{2})});

  caors::containers::vector<caors::data::record_field> members;
  members.push_back(caors::data::record_field{
      "items",
      caors::data::value::sequence(caors::data::sequence_mode::positional, items).value(),
  });

  const std::array<ser::schema_node, 3> nodes{
      ser::schema_record{{}, 0, {{"items", 1, true}}},
      ser::schema_sequence{2, caors::data::sequence_mode::positional},
      caors::data::value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  const auto text = ser::json::encode(schema, caors::data::value::record({}, members).value());
  REQUIRE(text);
  CHECK(*text == R"({"items":[1,2]})");
}

TEST_CASE("serialization - JSON escapes every ASCII control byte", "[serialization]") {
  caors::containers::string control;
  for (unsigned int byte = 0; byte < 0x20U; ++byte) {
    control.push_back(static_cast<char>(byte));
  }

  caors::containers::string encoded;
  caors::serialization::json::field_writer writer{encoded};
  REQUIRE(writer.write_string(control).succeeded());
  CHECK(encoded.find("\\u0000") != caors::containers::string::npos);
  CHECK(encoded.find("\\u001f") != caors::containers::string::npos);
  for (const unsigned char byte : encoded) {
    CHECK(byte >= 0x20U);
  }

  const auto decoded = caors::serialization::json::parse(encoded);
  REQUIRE(decoded.succeeded());
  REQUIRE(decoded->as_string());
  CHECK(*decoded->as_string() == control);
}

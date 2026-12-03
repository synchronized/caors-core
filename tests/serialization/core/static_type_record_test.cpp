// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_static_type_record_context_memory_resource_constructs_empty_wrapper_values_test.cpp

#include "serialization_static_type_record_test_support.h"

#include <limits>

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::static_type_record;

TEST_CASE("serialization - context memory resource constructs empty wrapper values",
          "[serialization]") {
  require_context_resource_holder_metadata();

  caors::tracking_resource tracking(&caors::get_system_memory_resource());
  caors::serialization::context context{};
  context.resolvers.memory.result_resource = &tracking;

  std::size_t allocation_count = 0;
  {
    context_resource_holder decoded{};
    caors::serialization::json_reader input{
        R"({"unique":{"value":7},"shared":{"value":9},"names":["Ada","Grace"],"maybe":"present","choice":[1,"variant"]})"};
    const caors::error status = caors::deserialize(context, decoded, input);
    REQUIRE(status.succeeded());

    REQUIRE(decoded.unique != nullptr);
    REQUIRE(decoded.shared != nullptr);
    CHECK(decoded.unique->value == 7);
    CHECK(decoded.shared->value == 9);
    REQUIRE(decoded.names.size() == 2);
    CHECK(decoded.names[0] == "Ada");
    CHECK(decoded.names[0].get_allocator().resource() == &tracking);
    CHECK(decoded.names[1] == "Grace");
    CHECK(decoded.names[1].get_allocator().resource() == &tracking);
    REQUIRE(decoded.maybe.has_value());
    CHECK(*decoded.maybe == "present");
    CHECK(decoded.maybe->get_allocator().resource() == &tracking);
    REQUIRE(std::holds_alternative<caors::string>(decoded.choice));
    CHECK(std::get<caors::string>(decoded.choice) == "variant");
    CHECK(std::get<caors::string>(decoded.choice).get_allocator().resource() == &tracking);

    allocation_count = tracking.statistics().allocation_count;
    CHECK(allocation_count >= 2);
    CHECK(tracking.statistics().bytes_in_use >= sizeof(context_resource_value) * 2);
  }

  CHECK(tracking.statistics().deallocation_count == allocation_count);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：serialization_static_type_record_enum_ops_handles_unregistered_enum_values_test.cpp

#include "serialization_static_type_record_test_support.h"

using namespace caors::tests::serialization;
using namespace caors::tests::serialization::static_type_record;

TEST_CASE("serialization - static enum data handles unregistered enum values", "[serialization]") {
  static_enum_color color = static_enum_color::blue;

  const caors::serialization::value_result ref_value =
      caors::serialization::to_value(caors::any_ref::from(color));
  REQUIRE(ref_value.succeeded());
  REQUIRE(ref_value->get_if<std::uint64_t>() != nullptr);
  CHECK(*ref_value->get_if<std::uint64_t>() == 2U);

  const caors::serialization::value_result owned_value =
      caors::serialization::to_value(caors::any::from(color));
  REQUIRE(owned_value.succeeded());
  REQUIRE(owned_value->get_if<std::uint64_t>() != nullptr);
  CHECK(*owned_value->get_if<std::uint64_t>() == 2U);

  require_serializable_property_type<static_enum_actor>(
      "caors.test.serialization.static_enum_actor", "colors", &static_enum_actor::colors);

  const static_enum_actor actor{{static_enum_color::blue, static_enum_color::red}};
  caors::serialization::json_field_writer writer;
  REQUIRE(caors::serialize(actor, writer).succeeded());
  const auto& text = writer.text();
  CHECK(text == R"({"colors":[2,1]})");

  static_enum_actor decoded{};
  caors::serialization::json_reader input{R"({"colors":[1,2]})"};
  const caors::error result = caors::deserialize(decoded, input);
  REQUIRE(result.succeeded());
  REQUIRE(decoded.colors.size() == 2);
  CHECK(decoded.colors[0] == static_enum_color::red);
  CHECK(decoded.colors[1] == static_enum_color::blue);
}

namespace {
enum legacy_flag : std::int8_t { stopped = -1, running = 2 };
enum class wide_state : std::uint64_t { zero = 0 };
struct numeric_enum_fields {
  legacy_flag flag = stopped;
  wide_state value = wide_state::zero;
};
} // namespace

TEST_CASE("传统枚举读写按登记值和底层整数范围恢复", "[serialization]") {
  REQUIRE(
      registration_result_ok(caors::registration::enum_<legacy_flag>("caors.test.enum.legacy_flag")
                                 .value("stopped", stopped)
                                 .value("running", running)
                                 .value("on", running)
                                 .commit()));
  REQUIRE(registration_result_ok(
      caors::registration::type_<numeric_enum_fields>("caors.test.enum.numeric_fields")
          .meta()
          .property("flag", &numeric_enum_fields::flag)
          .property("value", &numeric_enum_fields::value)
          .serialization()
          .commit()));
  numeric_enum_fields object{};
  caors::serialization::json_reader object_input{R"({"flag":2,"value":18446744073709551615})"};
  REQUIRE(caors::deserialize(object, object_input).succeeded());
  CHECK(object.flag == running);
  CHECK(static_cast<std::uint64_t>(object.value) == std::numeric_limits<std::uint64_t>::max());
  caors::serialization::json_field_writer writer;
  REQUIRE(caors::serialize(object, writer).succeeded());
  const auto& json = writer.text();
  CHECK(json == R"({"flag":2,"value":18446744073709551615})");

  caors::serialization::json_reader next_input{R"({"flag":3})"};
  CHECK(caors::deserialize(object, next_input) == caors::serialization::errc::invalid_argument);
  CHECK(object.flag == running);
  caors::serialization::json_reader last_input{R"({"flag":2,"value":-1})"};
  CHECK(caors::deserialize(object, last_input) == caors::serialization::errc::invalid_argument);
  CHECK(static_cast<std::uint64_t>(object.value) == std::numeric_limits<std::uint64_t>::max());

  auto record = [](std::uint64_t flag) {
    const std::array fields{caors::core::record_field{"flag", caors::core::value{flag}},
                            caors::core::record_field{"value", caors::core::value{7}}};
    return caors::core::value::record({}, fields).value();
  };
  numeric_enum_fields decoded{};
  REQUIRE(caors::read_value_from(decoded, record(2)).succeeded());
  CHECK(decoded.flag == running);
  CHECK(static_cast<std::uint64_t>(decoded.value) == 7);
  CHECK(caors::read_value_from(decoded, record(UINT64_MAX)) ==
        caors::serialization::errc::invalid_argument);
  CHECK(decoded.flag == running);
}

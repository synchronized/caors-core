// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：serialization_static_type_record_context_memory_resource_constructs_empty_wrapper_values_test.cpp

#include "legacy_field_test_support.h"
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
    const caors::error status = read_legacy_fields(context, decoded, input);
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

TEST_CASE("冻结计划从只读和拥有型枚举采集登记名称", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  auto registration =
      types.type<static_enum_color>(caors::guid::literal("3370eb43-11ef-49b3-83fa-b0417099c094"));
  registration.value("blue", static_enum_color::blue);
  REQUIRE_FALSE(registration.commit());
  const auto registry = types.build().value();
  const auto type = registry.resolve<static_enum_color>();
  ser::plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<static_enum_color>(ser::plan_operation::capture));
  const auto plans = builder.build().value();
  const auto plan = plans.find(type).value();
  const auto color = static_enum_color::blue;
  const auto owned = caors::any::copy_from_raw(type, &color);
  for (auto ref : {caors::meta::make_any_ref(type, color), owned.borrow()}) {
    const auto value = plan.capture(ref);
    REQUIRE(value);
    CHECK(*value == caors::core::value{std::string_view{"blue"}});
  }
}

TEST_CASE("serialization - static enum data handles unregistered enum values", "[serialization]") {
  require_serializable_property_type<static_enum_actor>(
      "caors.test.serialization.static_enum_actor", "colors", &static_enum_actor::colors);

  const static_enum_actor actor{{static_enum_color::blue, static_enum_color::red}};
  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields({}, actor, writer).succeeded());
  const auto& text = writer.text();
  CHECK(text == R"({"colors":[2,1]})");

  static_enum_actor decoded{};
  caors::serialization::json_reader input{R"({"colors":[1,2]})"};
  const caors::error result = read_legacy_fields({}, decoded, input);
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
  REQUIRE(read_legacy_fields({}, object, object_input).succeeded());
  CHECK(object.flag == running);
  CHECK(static_cast<std::uint64_t>(object.value) == std::numeric_limits<std::uint64_t>::max());
  caors::serialization::json_field_writer writer;
  REQUIRE(write_legacy_fields({}, object, writer).succeeded());
  const auto& json = writer.text();
  CHECK(json == R"({"flag":2,"value":18446744073709551615})");

  caors::serialization::json_reader next_input{R"({"flag":3})"};
  CHECK(read_legacy_fields({}, object, next_input) == caors::serialization::errc::invalid_argument);
  CHECK(object.flag == running);
  caors::serialization::json_reader last_input{R"({"flag":2,"value":-1})"};
  CHECK(read_legacy_fields({}, object, last_input) == caors::serialization::errc::invalid_argument);
  CHECK(static_cast<std::uint64_t>(object.value) == std::numeric_limits<std::uint64_t>::max());

  auto record = [](std::uint64_t flag) {
    const std::array fields{caors::core::record_field{"flag", caors::core::value{flag}},
                            caors::core::record_field{"value", caors::core::value{7}}};
    return caors::core::value::record({}, fields).value();
  };
  numeric_enum_fields decoded{};
  const auto valid_value = record(2);
  caors::serialization::field_value_reader valid_reader{valid_value};
  REQUIRE(read_legacy_fields({}, decoded, valid_reader).succeeded());
  CHECK(decoded.flag == running);
  CHECK(static_cast<std::uint64_t>(decoded.value) == 7);
  const auto overflow_value = record(UINT64_MAX);
  caors::serialization::field_value_reader overflow_reader{overflow_value};
  CHECK(read_legacy_fields({}, decoded, overflow_reader) ==
        caors::serialization::errc::invalid_argument);
  CHECK(decoded.flag == running);
}

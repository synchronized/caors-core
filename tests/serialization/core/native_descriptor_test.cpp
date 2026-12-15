// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/memory.h"
#include "caors/meta/cap/representation/model.h"
#include "caors/serialization/json.h"

#include <limits>

using namespace caors::tests::serialization;

namespace {
enum class static_enum_color : unsigned char { red = 1, blue = 2 };
struct static_enum_actor {
  std::vector<static_enum_color> colors;
};
} // namespace

TEST_CASE("标准容器内的拥有型字符串使用 Plan 的结果资源", "[serialization][memory]") {
  struct names_record {
    std::vector<caors::string> names;
  };
  auto [plans, type] = single_field_plans<names_record, &names_record::names>(
      caors::guid::literal("88f49535-562b-4bff-99dd-4f073036bf19"), "names");
  auto plan = plans.find(type).value();
  caors::tracking_resource result{&caors::default_resource()};
  {
    caors::tracking_resource scratch{&caors::default_resource()};
    names_record restored;
    caors::serialization::execution_options options;
    options.result_resource = &result;
    options.scratch_resource = &scratch;
    REQUIRE(caors::serialization::json::restore_into(
        plan, restored,
        R"({"names":["first name long enough to allocate","second name long enough to allocate"]})",
        options));
    REQUIRE(restored.names.size() == 2);
    CHECK(restored.names[0] == "first name long enough to allocate");
    CHECK(restored.names[1] == "second name long enough to allocate");
    for (const auto& name : restored.names)
      CHECK(name.get_allocator().resource() == &result);
    CHECK(result.statistics().bytes_in_use > 0);
  }
  CHECK(result.statistics().bytes_in_use == 0);
  CHECK(result.statistics().allocation_count == result.statistics().deallocation_count);
}

TEST_CASE("冻结计划从只读和拥有型枚举采集登记名称", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  auto registration = types.type<static_enum_color>(
      caors::stable_type_id::literal("3370eb43-11ef-49b3-83fa-b0417099c094"));
  registration.value("blue", static_enum_color::blue);
  REQUIRE(registration.commit().ok());
  const auto registry = types.build().value();
  const auto type = registry.resolve<static_enum_color>();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<static_enum_color>(ser::plan_operation::capture).ok());
  const auto plans = builder.build().value();
  const auto plan = plans.find(type).value();
  const auto color = static_enum_color::blue;
  const auto owned = caors::any::copy_from_raw(type, &color);
  for (auto ref : {caors::meta::make_any_ref(type, color), owned.borrow()}) {
    const auto value = plan.capture(ref);
    REQUIRE(value);
    CHECK(*value == caors::value::text("blue").value());
  }
}

namespace {
using namespace caors;
namespace ser = caors::serialization;

enum legacy_flag : std::int8_t { stopped = -1, running = 2 };
enum class wide_state : std::uint64_t {};

struct wide_state_representation {
  static constexpr bool enabled = true;
  using value_type = wide_state;
  using representation_type = std::uint64_t;
  static representation_type to_representation(value_type value) {
    return static_cast<representation_type>(value);
  }
  static value_type from_representation(representation_type value) {
    return static_cast<value_type>(value);
  }
};

struct enum_fields {
  legacy_flag flag = stopped;
  wide_state value{};
};
} // namespace

TEST_CASE("枚举序列按名称往返，拒绝未知名称并定位未登记的元素", "[serialization]") {
  meta::registry_builder types;
  auto colors = types.type<static_enum_color>(
      caors::stable_type_id::literal("3370eb43-11ef-49b3-83fa-b0417099c094"));
  colors.value("red", static_enum_color::red);
  colors.value("blue", static_enum_color::blue);
  REQUIRE(colors.commit().ok());
  REQUIRE(types
              .type<static_enum_actor>(
                  caors::stable_type_id::literal("512b74b1-3753-42aa-9d81-643bb4a95147"))
              .property<&static_enum_actor::colors>("colors")(ser::field{})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto [plans, type] = record_plans<static_enum_actor>(types);
  const auto plan = plans.find(type).value();
  static_enum_actor actor{{static_enum_color::blue, static_enum_color::red}};
  CHECK(caors::serialization::json::encode(plan, actor).value() == R"({"colors":["blue","red"]})");
  REQUIRE(caors::serialization::json::restore_into(plan, actor, R"({"colors":["red","blue"]})"));
  const std::vector expected{static_enum_color::red, static_enum_color::blue};
  CHECK(actor.colors == expected);
  const auto invalid =
      caors::serialization::json::restore_into(plan, actor, R"({"colors":["blue","green"]})");
  REQUIRE_FALSE(invalid);
  CHECK(actor.colors == expected);
  actor.colors[1] = static_cast<static_enum_color>(9);
  const auto capture = plan.capture(meta::make_any_ref(type, actor));
  REQUIRE_FALSE(capture);
  CHECK(capture.error().cause == ser::errc::not_found);
  CHECK(capture.error().path == caors::vector<caors::string>{"colors", "1"});
}

TEST_CASE("同一记录可分别保存枚举名称和显式的无符号整数表示", "[serialization]") {
  meta::registry_builder types;
  auto flags = types.type<legacy_flag>(
      caors::stable_type_id::literal("9630c2c9-91fa-47c7-86ca-51980b9b10a0"));
  flags.value("stopped", stopped);
  flags.value("running", running);
  REQUIRE(flags.commit().ok());
  using contract = meta::cap::representation;
  REQUIRE(
      types.type<wide_state>(caors::stable_type_id::literal("526f885b-936e-4198-bbae-afac93246efb"))
          .capability(meta::cap::model<contract, wide_state_representation>::make())
          .metadata(ser::use_capability<contract>{})
          .commit()
          .ok());
  REQUIRE(
      types
          .type<enum_fields>(caors::stable_type_id::literal("11f489be-95c9-4bdb-ad39-5aba6d50600e"))
          .property<&enum_fields::flag>("flag")
          .property<&enum_fields::value>("value")
          .metadata(ser::record{ser::record_policy::all})
          .commit()
          .ok());
  auto [plans, type] = record_plans<enum_fields>(types);
  const auto plan = plans.find(type).value();
  constexpr std::string_view json = R"({"flag":"running","value":18446744073709551615})";
  enum_fields actor;
  REQUIRE(caors::serialization::json::restore_into(plan, actor, json));
  CHECK(actor.flag == running);
  CHECK(static_cast<std::uint64_t>(actor.value) == std::numeric_limits<std::uint64_t>::max());
  CHECK(caors::serialization::json::encode(plan, actor).value() == json);
  const auto saved = plan.capture(meta::make_any_ref(type, actor));
  REQUIRE(saved);
  enum_fields restored;
  REQUIRE(plan.restore_into(meta::make_any_ref(type, restored), *saved));
  CHECK(restored.flag == running);
  CHECK(restored.value == actor.value);
  for (auto bad : {R"({"flag":2})", R"({"flag":"unknown"})", R"({"value":-1})"}) {
    CHECK_FALSE(caors::serialization::json::restore_into(plan, restored, bad));
    CHECK(restored.flag == running);
    CHECK(restored.value == actor.value);
  }
}

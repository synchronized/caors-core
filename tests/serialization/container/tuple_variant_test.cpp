// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "actor_plan_test_support.h"
#include "caors/meta/cap/representation/model.h"
#include "caors/serialization/error.h"
#include "caors/serialization/json.h"
#include "owned_int_test_support.h"
#include <memory>

using namespace caors::tests::serialization;

TEST_CASE("冻结计划将异质 pair 字段按具名记录往返", "[serialization]") {
  namespace ser = caors::serialization;
  using entry = decltype(pair_actor::entry);
  constexpr auto entry_id = caors::guid::literal("a7d5df81-0e0b-4b3a-b0b6-06d55b49bb1b");
  caors::meta::registry_builder types;
  REQUIRE(types.type<entry>(caors::stable_type_id{entry_id})
              .property<&entry::first>("number")
              .property<&entry::second>("name")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  REQUIRE(
      types.type<pair_actor>(caors::stable_type_id::literal("f7d643eb-47cd-48f9-af67-c606c93da003"))
          .property<&pair_actor::entry>("entry")
          .metadata(ser::record{ser::record_policy::all})
          .commit()
          .ok());
  auto [plans, type] = record_plans<pair_actor>(types);
  const auto plan = plans.find(type).value();
  const pair_actor actor{{7, caors::string{"seven"}}};
  const auto captured = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(captured);
  const auto* field = captured->find_field("entry");
  REQUIRE(field);
  const std::array fields{caors::record_field{"number", caors::value{7}},
                          caors::record_field{"name", caors::value::text("seven").value()}};
  CHECK(field->content == caors::value::record(entry_id, fields).value());
  pair_actor decoded{};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *captured));
  CHECK(decoded.entry == actor.entry);
  REQUIRE(caors::serialization::json::restore_into(plan, decoded,
                                                   R"({"entry":{"number":9,"name":"nine"}})"));
  CHECK(decoded.entry.first == 9);
  CHECK(decoded.entry.second == "nine");
}

namespace {
namespace ser = caors::serialization;
using tuple_entry = decltype(tuple_actor::entry);

struct entry_fields {
  int number;
  caors::string name;
  float weight;
};

struct entry_representation {
  static constexpr bool enabled = true;
  using value_type = tuple_entry;
  using representation_type = entry_fields;
  static entry_fields to_representation(const tuple_entry& entry) {
    const auto& [number, name, weight] = entry;
    return {number, name, weight};
  }
  static tuple_entry from_representation(const entry_fields& fields) {
    return {fields.number, fields.name, fields.weight};
  }
};

struct coordinates {
  static constexpr bool enabled = true;
  using value_type = std::pair<int, int>;
  using representation_type = std::array<int, 2>;
  static representation_type to_representation(const value_type& value) {
    return {value.first, value.second};
  }
  static value_type from_representation(const representation_type& value) {
    return {value[0], value[1]};
  }
};
} // namespace

TEST_CASE("异质 tuple 字段使用显式具名表达，失败时保留目标", "[serialization]") {
  caors::meta::registry_builder types;
  using contract = caors::meta::cap::representation;
  REQUIRE(types
              .type<entry_fields>(
                  caors::stable_type_id::literal("9261cf5f-a5c4-4005-a152-f45e0e2127e8"))
              .property<&entry_fields::number>("number")(ser::field{.required = true})
              .property<&entry_fields::name>("name")(ser::field{.required = true})
              .property<&entry_fields::weight>("weight")(ser::field{.required = true})
              .metadata(ser::record{})
              .commit()
              .ok());
  REQUIRE(
      types
          .type<tuple_entry>(caors::stable_type_id::literal("8613bcfb-7d69-4933-8800-888257020286"))
          .capability(caors::meta::cap::model<contract, entry_representation>::make())
          .metadata(ser::use_capability<contract>{})
          .commit()
          .ok());
  REQUIRE(
      types
          .type<tuple_actor>(caors::stable_type_id::literal("de56c991-f960-4179-860c-9aedbfaeaba8"))
          .property<&tuple_actor::entry>("entry")(ser::field{})
          .metadata(ser::record{})
          .commit()
          .ok());
  auto [plans, type] = record_plans<tuple_actor>(types);
  auto plan = plans.find(type).value();
  const tuple_actor source{{7, "seven", 1.5F}};
  const auto text = caors::serialization::json::encode(plan, source).value();
  CHECK(text == R"({"entry":{"name":"seven","number":7,"weight":1.5}})");
  tuple_actor restored;
  REQUIRE(caors::serialization::json::restore_into(plan, restored, text));
  CHECK(restored.entry == source.entry);
  CHECK_FALSE(caors::serialization::json::restore_into(plan, restored,
                                                       R"({"entry":{"number":9,"name":"nine"}})"));
  CHECK_FALSE(
      caors::serialization::json::restore_into(plan, restored, R"({"entry":[9,"nine",2.5]})"));
  CHECK(restored.entry == source.entry);
}

TEST_CASE("记录中的 variant 按稳定标签采集和恢复异质分支", "[serialization]") {
  namespace ser = caors::serialization;
  constexpr auto domain = caors::guid::literal("baa3a517-e409-4d4b-b806-bdf9f4781130");
  caors::meta::registry_builder types;
  REQUIRE(types
              .type<decltype(variant_actor::entry)>(
                  caors::stable_type_id::literal("d934e8ab-dbda-42a1-80be-bad5332838a3"))
              .metadata(ser::variant_schema{domain, {10, 20, 30}})
              .commit()
              .ok());
  REQUIRE(types
              .type<variant_actor>(
                  caors::stable_type_id::literal("074b1223-6c61-4caf-9143-ebdaba885239"))
              .property<&variant_actor::entry>("entry")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [plans, type] = record_plans<variant_actor>(types);
  const auto plan = plans.find(type).value();
  const variant_actor actor{caors::string{"seven"}};
  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value);
  const auto* entry = value->find_field("entry");
  REQUIRE(entry);
  CHECK(entry->content ==
        caors::value::tagged(caors::scoped_tag{domain, 20}, caors::value::text("seven").value())
            .value());
  variant_actor decoded{2.5F};
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  CHECK(decoded.entry == actor.entry);
  const variant_actor next{2.5F};
  const auto json = caors::serialization::json::encode(plan, next);
  REQUIRE(json);
  REQUIRE(caors::serialization::json::restore_into(plan, decoded, *json));
  CHECK(decoded.entry == next.entry);
  for (auto bad : {R"({"entry":{"$case":40,"$value":1}})", R"({"entry":{"$case":10}})",
                   R"({"entry":{"$case":10,"$value":"bad"}})"}) {
    REQUIRE_FALSE(caors::serialization::json::restore_into(plan, decoded, bad));
    CHECK(decoded.entry == next.entry);
  }
}

namespace {
struct repeated_variant_actor {
  std::variant<int, int, std::unique_ptr<int>> entry{std::in_place_index<0>, 3};
};
} // namespace

TEST_CASE("只移动宿主按稳定标签恢复同类型的不同分支", "[serialization]") {
  namespace ser = caors::serialization;
  caors::meta::registry_builder types;
  REQUIRE(register_owned_int(types).ok());
  REQUIRE(types
              .type<decltype(repeated_variant_actor::entry)>(
                  caors::stable_type_id::literal("1ba2486e-dc4e-4139-abde-4be6edfcaba0"))
              .metadata(ser::variant_schema{
                  caors::guid::literal("3e319834-f68a-4258-b102-a0e61374da2e"), {90, 40, 70}})
              .commit()
              .ok());
  REQUIRE(types
              .type<repeated_variant_actor>(
                  caors::stable_type_id::literal("8c5f860d-e704-4f65-abbc-bf48dece9106"))
              .property<&repeated_variant_actor::entry>("entry")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  auto [plans, type] = record_plans<repeated_variant_actor>(types);
  const auto plan = plans.find(type).value();
  repeated_variant_actor actor;
  REQUIRE_FALSE(caors::serialization::json::restore_into(
      plan, actor, R"({"entry":{"$case":40,"$value":"bad"}})"));
  REQUIRE(actor.entry.index() == 0);
  CHECK(std::get<0>(actor.entry) == 3);
  REQUIRE(caors::serialization::json::restore_into(plan, actor,
                                                   R"({"entry":{"$case":40,"$value":11}})"));
  REQUIRE(actor.entry.index() == 1);
  CHECK(std::get<1>(actor.entry) == 11);
  const auto json = caors::serialization::json::encode(plan, actor);
  REQUIRE(json);
  CHECK(*json == R"({"entry":{"$case":40,"$value":11}})");
  actor.entry.emplace<2>(std::make_unique<int>(12));
  const auto value = plan.capture(caors::meta::make_any_ref(type, actor));
  REQUIRE(value);
  repeated_variant_actor decoded;
  REQUIRE(plan.restore_into(caors::meta::make_any_ref(type, decoded), *value));
  REQUIRE(decoded.entry.index() == 2);
  REQUIRE(std::get<2>(decoded.entry));
  CHECK(*std::get<2>(decoded.entry) == 12);
}

TEST_CASE("显式二元素数组表达保留位置格式，长度或元素无效时保留原值", "[serialization]") {
  using point = coordinates::value_type;
  using contract = caors::meta::cap::representation;
  caors::meta::registry_builder types;
  REQUIRE(types.type<point>(caors::stable_type_id::literal("ed433d65-b317-4cd1-8669-4f5bd8aa29e8"))
              .capability(caors::meta::cap::model<contract, coordinates>::make())
              .metadata(ser::use_capability<contract>{})
              .commit()
              .ok());
  auto [plans, type] = record_plans<point>(types);
  const auto plan = plans.find(type).value();
  point value{3, 4};
  CHECK(caors::serialization::json::encode(plan, value).value() == "[3,4]");
  for (auto invalid : {"[8]", "[8,9,10]", "[8,{}]"}) {
    CHECK_FALSE(caors::serialization::json::restore_into(plan, value, invalid));
    CHECK(value == point{3, 4});
  }
  REQUIRE(caors::serialization::json::restore_into(plan, value, "[8,9]"));
  CHECK(value == point{8, 9});
}

TEST_CASE("空 tuple 可显式登记为空记录，只读 pair 字段只允许采集", "[serialization]") {
  using empty = std::tuple<>;
  using mixed = std::pair<int, const int>;
  caors::meta::registry_builder types;
  REQUIRE(types.type<empty>(caors::stable_type_id::literal("10b3b870-ccef-41ee-ab41-b94fd4688432"))
              .metadata(ser::record{})
              .commit()
              .ok());
  REQUIRE(types.type<mixed>(caors::stable_type_id::literal("8a804e26-f907-47ee-9970-f2aa8e48a103"))
              .property<&mixed::first>("left")
              .property<&mixed::second>("right")
              .metadata(ser::record{ser::record_policy::all})
              .commit()
              .ok());
  const auto registry = types.build().value();
  ser::plan_set_builder builder{registry};
  REQUIRE(builder.add_root<empty>(ser::plan_operation::capture | ser::plan_operation::restore_into)
              .ok());
  REQUIRE(builder.add_root<mixed>(ser::plan_operation::capture).ok());
  const auto plans = builder.build().value();
  const auto empty_plan = plans.find(registry.resolve<empty>()).value();
  empty blank;
  CHECK(caors::serialization::json::encode(empty_plan, blank).value() == "{}");
  REQUIRE(caors::serialization::json::restore_into(empty_plan, blank, "{}"));
  const auto plan = plans.find(registry.resolve<mixed>()).value();
  mixed source{3, 4};
  CHECK(caors::serialization::json::encode(plan, source).value() == R"({"left":3,"right":4})");
  ser::plan_set_builder reader{registry};
  REQUIRE(reader.add_root<mixed>(ser::plan_operation::restore_into).ok());
  const auto rejected = reader.build();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().path == caors::vector<caors::string>{"right"});

  caors::meta::registry_builder intrinsic;
  ser::plan_set_builder implicit{intrinsic.build().value()};
  REQUIRE(implicit.add_root<tuple_entry>(ser::plan_operation::capture).ok());
  const auto unsupported = implicit.build();
  REQUIRE_FALSE(unsupported);
  CHECK(unsupported.error().cause == ser::errc::unsupported);
}

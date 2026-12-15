// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "serialization_test_support.h"

namespace {
using namespace caors;
namespace ser = caors::serialization;

struct text_snapshot {
  static error write(ser::writer& out, const std::string_view& text) {
    return out.write_string(text);
  }
};

struct scores_snapshot {
  static error write(ser::writer& out, const std::span<int>& scores) {
    if (auto status = out.begin_sequence(caors::sequence_mode::positional, scores.size());
        status.failed())
      return status;
    for (auto score : scores)
      if (auto status = out.write_i64(score); status.failed())
        return status;
    return out.end_sequence();
  }
};

constexpr auto text_id = guid::literal("32eb257a-83b3-4638-b352-74be780beea6");

TEST_CASE("借用文本不能通过内建 Scalar 获得持久化资格", "[serialization]") {
  meta::registry_builder types;
  SECTION("默认策略") {}
  SECTION("显式选择 Scalar") {
    REQUIRE(types.type<std::string_view>(caors::stable_type_id{text_id})
                .metadata(ser::use_capability<meta::cap::scalar>{})
                .commit()
                .ok());
  }
  auto registry = types.build().value();
  for (auto operation : {ser::plan_operation::capture, ser::plan_operation::restore_into}) {
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<std::string_view>(operation).ok());
    auto rejected = plans.build();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().cause == ser::errc::unsupported);
  }
}

TEST_CASE("显式只写 Codec 生成独立的文本和序列快照", "[serialization][codec]") {
  meta::registry_builder types;
  REQUIRE(types.type<std::string_view>(caors::stable_type_id{text_id})
              .capability(ser::cap::codec::of<std::string_view, text_snapshot>())
              .commit()
              .ok());
  REQUIRE(types
              .type<std::span<int>>(
                  caors::stable_type_id::literal("c6943dc5-6625-4418-bf18-cf682e062ad4"))
              .capability(ser::cap::codec::of<std::span<int>, scores_snapshot>())
              .commit()
              .ok());
  auto registry = types.build().value();
  const auto text_type = registry.resolve<std::string_view>();
  const auto scores_type = registry.resolve<std::span<int>>();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root(text_type, ser::plan_operation::capture).ok());
  REQUIRE(plans.add_root(scores_type, ser::plan_operation::capture).ok());
  const auto owned_text = registry.resolve<std::string>();
  const auto owned_scores = registry.resolve<std::vector<int>>();
  REQUIRE(plans.add_root(owned_text, ser::plan_operation::restore_into).ok());
  REQUIRE(plans.add_root(owned_scores, ser::plan_operation::restore_into).ok());
  auto frozen = plans.build().value();

  const auto text = [&] {
    std::string storage = "a borrowed name";
    std::string_view view{storage};
    return frozen.find(text_type).value().capture(meta::make_any_ref(text_type, view)).value();
  }();
  std::string restored_text;
  REQUIRE(frozen.find(owned_text)
              .value()
              .restore_into(meta::make_any_ref(owned_text, restored_text), text));
  CHECK(restored_text == "a borrowed name");

  const auto scores = [&] {
    std::array storage{4, 7};
    std::span<int> view{storage};
    return frozen.find(scores_type).value().capture(meta::make_any_ref(scores_type, view)).value();
  }();
  std::vector<int> restored_scores;
  REQUIRE(frozen.find(owned_scores)
              .value()
              .restore_into(meta::make_any_ref(owned_scores, restored_scores), scores));
  CHECK(restored_scores == std::vector<int>{4, 7});

  for (auto type : {text_type, scores_type}) {
    for (auto operation : {ser::plan_operation::restore_into, ser::plan_operation::construct,
                           ser::plan_operation::replace}) {
      ser::plan_set_builder readers{registry};
      REQUIRE(readers.add_root(type, operation).ok());
      auto rejected = readers.build();
      REQUIRE_FALSE(rejected);
      CHECK(rejected.error().cause == ser::errc::unsupported);
    }
  }
}

TEST_CASE("借用文本作为记录字段可采集，恢复时在冻结阶段报告字段名", "[serialization][codec]") {
  struct label {
    std::string_view name;
  };
  meta::registry_builder types;
  REQUIRE(types.type<std::string_view>(caors::stable_type_id{text_id})
              .capability(ser::cap::codec::of<std::string_view, text_snapshot>())
              .commit()
              .ok());
  REQUIRE(types.type<label>(caors::stable_type_id::literal("2d94082c-c7af-45a4-86e4-2e774e6e95c7"))
              .property<&label::name>("name")(ser::field{})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto registry = types.build().value();
  const auto type = registry.resolve<label>();
  ser::plan_set_builder writer{registry};
  REQUIRE(writer.add_root(type, ser::plan_operation::capture).ok());
  const auto plans = writer.build().value();
  const auto plan = plans.find(type).value();
  const auto snapshot = [&] {
    std::string temporary = "borrowed from the game";
    label source{temporary};
    return plan.capture(meta::make_any_ref(type, source)).value();
  }();
  const auto* field = snapshot.find_field("name");
  REQUIRE(field);
  REQUIRE(field->content.as_string());
  CHECK(*field->content.as_string() == "borrowed from the game");

  ser::plan_set_builder reader{registry};
  REQUIRE(reader.add_root(type, ser::plan_operation::restore_into).ok());
  const auto rejected = reader.build();
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().cause == ser::errc::unsupported);
  CHECK(rejected.error().path == caors::vector<caors::string>{"name"});
}
} // namespace

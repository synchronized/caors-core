// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/record_migration.h"
#include "caors/serialization/value_json.h"

#include <array>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = caors::serialization;
using kind = core::value_kind;
constexpr auto save_guid = guid::literal("4c1833d5-67bc-400c-82ae-416ffd58c65a");
constexpr auto stats_guid = guid::literal("62a2c3c9-f487-49a7-908d-32a29d4d4057");

struct stats {
  int score{};
  int bonus = 3;
  bool future{};
};
struct save {
  stats player;
  int legacy_score{};
};

auto schema_pair() {
  ser::record_schema root{
      save_guid,
      4,
      {{"player", kind::record, true, stats_guid}, {"legacy_score", kind::int64, true}}};
  ser::record_schema old_stats{
      stats_guid,
      1,
      {{"legacy_score", kind::int64, true}, {"removed", kind::boolean}, {"bonus", kind::int64}}};
  ser::record_schema new_stats{
      stats_guid,
      2,
      {{"score", kind::int64, true}, {"bonus", kind::int64}, {"future", kind::boolean}}};
  return std::pair{std::array{root, old_stats}, std::array{new_stats, root}};
}

const ser::record_revision upgrade{stats_guid, 1, 2, {{"legacy_score", "score"}}, {"removed"}};

auto compile_step() {
  auto [source, target] = schema_pair();
  return ser::record_migration::build(save_guid, source, target, upgrade);
}

core::value_path path(std::initializer_list<std::string_view> names) {
  core::value_path result;
  for (auto name : names)
    result.emplace_back(core::property_step{base::string{name}});
  return result;
}

core::value archived() {
  constexpr auto text = R"({"$format":"caors.value","$version":1,"$value":{
    "$kind":"record","$type":"4c1833d5-67bc-400c-82ae-416ffd58c65a","$value":{
      "legacy_score":{"$kind":"i64","$value":"9"},
      "player":{"$kind":"record","$type":"62a2c3c9-f487-49a7-908d-32a29d4d4057","$value":{
        "legacy_score":{"$kind":"i64","$value":"77"},"removed":{"$kind":"bool","$value":true}
      }}
    }}})";
  return ser::decode_value_json(text).value();
}

TEST_CASE("旧存档和持久化字段路径使用同一相邻版本规则", "[serialization][migration]") {
  const auto compiled = compile_step();
  REQUIRE(compiled);
  const auto old = archived();
  const auto old_path = path({"player", "legacy_score"});
  auto current = compiled->migrate(old);
  REQUIRE(current);
  auto mapped = compiled->migrate_path(old_path);
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  CHECK(core::read_path(*current, mapped.path).value() == core::value{77});
  CHECK(core::read_path(old, old_path).value() == core::value{77});
  CHECK_FALSE(core::read_path(*current, old_path));
  CHECK_FALSE(core::read_path(*current, path({"player", "removed"})));
  CHECK_FALSE(core::read_path(*current, path({"player", "bonus"})));
  CHECK_FALSE(core::read_path(*current, path({"player", "future"})));
  for (auto original : {path({}), path({"legacy_score"}), path({"player", "bonus"})}) {
    auto same = compiled->migrate_path(original);
    REQUIRE(same.status == ser::path_mapping_status::unchanged);
    REQUIRE(same.path.size() == original.size());
    for (std::size_t i = 0; i < original.size(); ++i)
      CHECK(std::get<core::property_step>(same.path[i]).name ==
            std::get<core::property_step>(original[i]).name);
  }
  CHECK(compiled->migrate_path(path({"player", "removed"})).status ==
        ser::path_mapping_status::removed);
  for (auto invalid :
       {path({"player", "score"}), path({"player", "removed", "x"}), path({"other"})})
    CHECK(compiled->migrate_path(invalid).status == ser::path_mapping_status::unresolved);
  CHECK(compiled->migrate_path(std::array<core::value_step, 1>{core::index_step{0}}).status ==
        ser::path_mapping_status::unresolved);

  // 加载阶段只登记当前游戏类型，历史数据和路径的迁移已独立完成。
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<stats>(stats_guid)
                    .metadata(ser::record{ser::record_policy::all})
                    .property<&stats::score>("score")
                    .property<&stats::bonus>("bonus")
                    .property<&stats::future>("future")
                    .commit());
  REQUIRE_FALSE(types.type<save>(save_guid)
                    .metadata(ser::record{ser::record_policy::all})
                    .property<&save::player>("player")
                    .property<&save::legacy_score>("legacy_score")
                    .commit());
  const auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE_FALSE(plans.add_root<save>(ser::plan_operation::restore_into));
  auto frozen = plans.build().value();
  auto type = registry.resolve<save>();
  save game{};
  REQUIRE(frozen.find(type).value().restore_into(meta::make_any_ref(type, game), *current));
  CHECK(game.player.score == 77);
  CHECK(game.player.bonus == 3);
  CHECK(game.legacy_score == 9);
}

TEST_CASE("字段迁移拒绝不一致的版本与契约", "[serialization][migration]") {
  auto [source, target] = schema_pair();
  auto rule = upgrade;
  auto build = [&] { return ser::record_migration::build(save_guid, source, target, rule); };
  SECTION("缺少历史依赖") {
    source[0].fields[0].record_type = guid::literal("79888a05-fa13-4bd3-a7bd-ca433b1409ac");
    auto missing = build();
    REQUIRE_FALSE(missing);
    CHECK(missing.error().cause == ser::errc::missing_type);
  }
  SECTION("同一快照重复类型") {
    source[1] = source[0];
    CHECK_FALSE(build());
  }
  SECTION("目标字段重名") {
    target[0].fields.push_back(target[0].fields[0]);
    CHECK_FALSE(build());
  }
  SECTION("源或目标版本与显式规则不符") {
    ++rule.from_version;
    CHECK_FALSE(build());
    rule.from_version = 1;
    target[0].version = 3;
    rule.to_version = 3;
    CHECK_FALSE(build());
    target[0].version = 0;
    rule.to_version = 0;
    CHECK_FALSE(build());
  }
  SECTION("改名导致覆盖") {
    source[1].fields.back().required = true;
    rule.renames.push_back({"bonus", "score"});
    auto conflict = build();
    REQUIRE_FALSE(conflict);
    CHECK(conflict.error().cause == ser::errc::duplicate_field);
  }
  SECTION("同一源字段同时删除和改名") {
    rule.removals.push_back("legacy_score");
    CHECK_FALSE(build());
  }
  SECTION("字段类型或必需性变化") {
    target[0].fields[0].kind = kind::uint64;
    CHECK_FALSE(build());
    target[0].fields[0].kind = kind::int64;
    target[0].fields.back().required = true;
    CHECK_FALSE(build());
  }
  SECTION("已删除的名称不能隐式成为同版的新字段") {
    target[0].fields.push_back({"removed", kind::uint64});
    CHECK_FALSE(build());
  }
  SECTION("未声明删除") {
    rule.removals.clear();
    CHECK_FALSE(build());
  }
  SECTION("未升级记录不能改契约") {
    target[1].fields.back().name = "other";
    CHECK_FALSE(build());
  }
  SECTION("只有种类、没有元素契约的复合值不能通过验证") {
    source[1].fields.back().kind = kind::sequence;
    CHECK_FALSE(build());
  }
}

TEST_CASE("源存档校验失败保留原值并返回字段路径", "[serialization][migration]") {
  const auto old = archived();
  const auto step = compile_step().value();
  const auto removed_path = path({"player", "removed"});
  auto broken = core::replace_path(old, removed_path, core::value{123}).value();
  auto error = step.migrate(broken);
  REQUIRE_FALSE(error);
  CHECK(error.error().cause == ser::errc::invalid_type);
  CHECK(error.error().type == stats_guid);
  CHECK(core::read_path(broken, error.error().path).value() == core::value{123});
  CHECK(core::read_path(old, removed_path).value() == core::value{true});
  const auto field = core::record_field{"score", core::value{7}};
  auto unknown =
      core::value::record(stats_guid,
                          std::array{core::record_field{"legacy_score", core::value{8}}, field})
          .value();
  auto wrong = core::replace_path(old, path({"player"}), unknown).value();
  auto unexpected_field = step.migrate(wrong);
  REQUIRE_FALSE(unexpected_field);
  CHECK(unexpected_field.error().cause == ser::errc::invalid_field);
  auto missing = core::value::record(stats_guid, {}).value();
  auto incomplete = step.migrate(core::replace_path(old, path({"player"}), missing).value());
  REQUIRE_FALSE(incomplete);
  REQUIRE(incomplete.error().path.size() == 2);
  CHECK(std::get<core::property_step>(incomplete.error().path.back()).name == "legacy_score");
  CHECK_FALSE(step.migrate(unknown));
  CHECK_FALSE(step.migrate(old, {.max_nodes = 4}));
  CHECK_FALSE(step.migrate(old, {.max_depth = 2}));
  CHECK(step.migrate(old, {.max_nodes = 5, .max_depth = 3}));
}

TEST_CASE("缺失的可选字段可独立映射路径，递归记录沿实际值终止", "[serialization][migration]") {
  const std::array source{ser::record_schema{
      stats_guid, 1, {{"child", kind::record, false, stats_guid}, {"old", kind::uint64}}}};
  const std::array target{ser::record_schema{
      stats_guid, 2, {{"child", kind::record, false, stats_guid}, {"new", kind::uint64}}}};
  const auto step =
      ser::record_migration::build(stats_guid, source, target, {stats_guid, 1, 2, {{"old", "new"}}})
          .value();
  const auto empty = core::value::record(stats_guid, {}).value();
  const auto parent =
      core::value::record(stats_guid, std::array{core::record_field{"child", empty}}).value();
  auto output = step.migrate(parent);
  REQUIRE(output);
  CHECK(output->as_record() == parent.as_record());
  auto result = step.migrate_path(path({"child", "old"}));
  REQUIRE(result.status == ser::path_mapping_status::remapped);
  CHECK(std::get<core::property_step>(result.path.back()).name == "new");
  CHECK_FALSE(core::read_path(*output, result.path));
}
} // namespace

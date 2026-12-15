// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/intrinsic_traits.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/record_migration.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <tuple>

namespace {
using namespace caors;
namespace ser = caors::serialization;
using kind = caors::value_kind;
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

// 两份快照各自持有节点；记录字段的 child 是本快照内的下标。
auto historical_nodes() {
  return caors::vector<ser::schema_node>{
      ser::schema_record{save_guid, 4, {{"player", 1, true}, {"legacy_score", 2, true}}},
      ser::schema_record{stats_guid, 1, {{"legacy_score", 2, true}, {"removed", 3}, {"bonus", 2}}},
      kind::int64, kind::boolean};
}

auto schema_pair() {
  auto source = historical_nodes();
  auto target = source;
  target[1] = ser::schema_record{stats_guid, 2, {{"score", 2, true}, {"bonus", 2}, {"future", 3}}};
  return std::pair{source, target};
}

const ser::record_revision upgrade{stats_guid, 1, 2, {{"legacy_score", "score"}}, {"removed"}};

auto compile_step(std::span<const ser::schema_node> source,
                  std::span<const ser::schema_node> target, const ser::record_revision& revision) {
  const std::array snapshots{ser::data_schema::build(source).value(),
                             ser::data_schema::build(target).value()};
  return ser::record_migration::build(snapshots, std::span{&revision, 1});
}

caors::value_path path(std::initializer_list<std::string_view> names) {
  caors::value_path result;
  for (auto name : names)
    result.emplace_back(caors::property_step{caors::string{name}});
  return result;
}

caors::value archived() {
  constexpr auto text = R"({"$format":"caors.value","$version":1,"$value":{
    "$kind":"record","$type":"4c1833d5-67bc-400c-82ae-416ffd58c65a","$value":{
      "legacy_score":{"$kind":"i64","$value":"9"},
      "player":{"$kind":"record","$type":"62a2c3c9-f487-49a7-908d-32a29d4d4057","$value":{
        "legacy_score":{"$kind":"i64","$value":"77"},"removed":{"$kind":"bool","$value":true}
      }}
    }}})";
  return ser::json::decode(text).value();
}

struct first_save {
  int points{};
};
struct next_save {
  int score{};
  int lives{};
};

TEST_CASE("两版冻结 Plan 通过已保存的源契约升级存档和字段路径", "[serialization][migration]") {
  // 第一版退出后只留下普通配置和自描述的契约快照。
  const auto [snapshot, json, bytes] = [] {
    meta::registry_builder types;
    REQUIRE(types.type<first_save>(caors::stable_type_id{save_guid})
                .metadata(ser::record{.version = 1})
                .property<&first_save::points>("points")(ser::field{.required = true})
                .commit()
                .ok());
    auto registry = types.build().value();
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<first_save>(ser::plan_operation::capture).ok());
    auto frozen = plans.build().value();
    auto source = frozen.find(registry.resolve<first_save>()).value();
    const first_save game{73};
    auto document = ser::encode_schema(source.export_schema().value()).value();
    return std::tuple{ser::json::encode(document).value(), ser::json::encode(source, game).value(),
                      ser::messagepack::encode(source, game).value()};
  }();

  meta::registry_builder types;
  REQUIRE(types.type<next_save>(caors::stable_type_id{save_guid})
              .metadata(ser::record{.version = 2})
              .property<&next_save::score>("score")(ser::field{.required = true})
              .property<&next_save::lives>("lives")(ser::field{.required = true})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<next_save>(ser::plan_operation::restore_into).ok());
  auto frozen = plans.build().value();
  auto target = frozen.find(registry.resolve<next_save>()).value();
  const std::array schemas{ser::decode_schema(ser::json::decode(snapshot).value()).value(),
                           target.export_schema().value()};
  const std::array rules{ser::record_revision{
      save_guid, 1, 2, {{"points", "score"}}, {}, {{"lives", caors::value{3}}}}};
  auto migration = ser::record_migration::build(schemas, rules).value();
  auto mapped = migration.migrate_path(path({"points"}));
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  const auto original = ser::json::decode(schemas.front(), json).value();
  auto from_bytes = ser::messagepack::decode(schemas.front(), bytes.view()).value();
  REQUIRE(from_bytes == original);
  auto upgraded = migration.migrate(original).value();
  CHECK(caors::read_path(upgraded, mapped.path).value() == caors::value{73});
  next_save restored;
  REQUIRE(target.restore_into(meta::make_any_ref(target.root_type(), restored), upgraded));
  CHECK(restored.score == 73);
  CHECK(restored.lives == 3);
}

TEST_CASE("旧存档和持久化字段路径使用同一相邻版本规则", "[serialization][migration]") {
  // 当前构建从冻结计划导出目标快照。只维护旧契约即可读取旧版自描述存档。
  meta::registry_builder types;
  REQUIRE(
      types.type<stats>(caors::stable_type_id{stats_guid})
          .metadata(ser::record{ser::record_policy::all, 2})
          .property<&stats::score>("runtime_score")(ser::field{.name = "score", .required = true})
          .property<&stats::bonus>("bonus")
          .property<&stats::future>("future")
          .commit()
          .ok());
  REQUIRE(types.type<save>(caors::stable_type_id{save_guid})
              .metadata(ser::record{ser::record_policy::all, 4})
              .property<&save::player>("player")(ser::field{.required = true})
              .property<&save::legacy_score>("legacy_score")(ser::field{.required = true})
              .commit()
              .ok());
  const auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<save>(ser::plan_operation::restore_into).ok());
  auto frozen = plans.build().value();
  auto type = registry.resolve<save>();
  auto plan = frozen.find(type).value();
  auto exported = plan.export_schema();
  REQUIRE(exported);
  const auto compiled = ser::record_migration::build(
      std::array{ser::data_schema::build(historical_nodes()).value(), *exported},
      std::span{&upgrade, 1});
  REQUIRE(compiled);
  const auto old = archived();
  const auto old_path = path({"player", "legacy_score"});
  auto current = compiled->migrate(old);
  REQUIRE(current);
  auto mapped = compiled->migrate_path(old_path);
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  CHECK(caors::read_path(*current, mapped.path).value() == caors::value{77});
  CHECK(caors::read_path(old, old_path).value() == caors::value{77});
  CHECK_FALSE(caors::read_path(*current, old_path));
  CHECK_FALSE(caors::read_path(*current, path({"player", "removed"})));
  CHECK_FALSE(caors::read_path(*current, path({"player", "bonus"})));
  CHECK_FALSE(caors::read_path(*current, path({"player", "future"})));
  for (auto original : {path({}), path({"legacy_score"}), path({"player", "bonus"})}) {
    auto same = compiled->migrate_path(original);
    REQUIRE(same.status == ser::path_mapping_status::unchanged);
    REQUIRE(same.path.size() == original.size());
    for (std::size_t i = 0; i < original.size(); ++i)
      CHECK(std::get<caors::property_step>(same.path[i]).name ==
            std::get<caors::property_step>(original[i]).name);
  }
  CHECK(compiled->migrate_path(path({"player", "removed"})).status ==
        ser::path_mapping_status::removed);
  for (auto invalid :
       {path({"player", "score"}), path({"player", "removed", "x"}), path({"other"})})
    CHECK(compiled->migrate_path(invalid).status == ser::path_mapping_status::unresolved);
  CHECK(compiled->migrate_path(std::array<caors::value_step, 1>{caors::index_step{0}}).status ==
        ser::path_mapping_status::unresolved);

  save game{};
  REQUIRE(plan.restore_into(meta::make_any_ref(type, game), *current));
  CHECK(game.player.score == 77);
  CHECK(game.player.bonus == 3);
  CHECK(game.legacy_score == 9);
}

TEST_CASE("字段迁移拒绝不一致的版本与契约", "[serialization][migration]") {
  auto [source, target] = schema_pair();
  auto rule = upgrade;
  auto& old_root = std::get<ser::schema_record>(source[0]);
  auto& old_stats = std::get<ser::schema_record>(source[1]);
  auto& new_root = std::get<ser::schema_record>(target[0]);
  auto& new_stats = std::get<ser::schema_record>(target[1]);
  auto build = [&] { return compile_step(source, target, rule); };
  SECTION("缺少历史依赖") {
    old_root.fields[0].child = source.size();
    const auto missing = ser::data_schema::build(source);
    REQUIRE_FALSE(missing);
    CHECK(missing.error().cause == ser::errc::invalid_field);
    CHECK(missing.error().node == 0);
  }
  SECTION("同一快照重复类型") {
    old_stats.type = old_root.type;
    CHECK_FALSE(ser::data_schema::build(source));
  }
  SECTION("目标字段重名") {
    new_stats.fields.push_back(new_stats.fields[0]);
    CHECK_FALSE(ser::data_schema::build(target));
  }
  SECTION("源或目标版本与显式规则不符") {
    ++rule.from_version;
    CHECK_FALSE(build());
    rule.from_version = 1;
    new_stats.version = 3;
    rule.to_version = 3;
    CHECK_FALSE(build());
    new_stats.version = 0;
    rule.to_version = 0;
    CHECK_FALSE(build());
  }
  SECTION("改名导致覆盖") {
    old_stats.fields.back().required = true;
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
    new_stats.fields[0].child = 3;
    CHECK_FALSE(build());
    new_stats.fields[0].child = 2;
    new_stats.fields.back().required = true;
    CHECK_FALSE(build());
  }
  SECTION("已删除的名称不能隐式成为同版的新字段") {
    new_stats.fields.push_back({"removed", 2});
    CHECK_FALSE(build());
  }
  SECTION("未声明删除") {
    rule.removals.clear();
    CHECK_FALSE(build());
  }
  SECTION("未升级记录不能改契约") {
    new_root.fields.back().name = "other";
    CHECK_FALSE(build());
  }
  SECTION("只有种类、没有元素契约的复合值不能通过验证") {
    source[2] = kind::sequence;
    CHECK_FALSE(ser::data_schema::build(source));
  }
}

TEST_CASE("源存档校验失败保留原值并返回字段路径", "[serialization][migration]") {
  const auto old = archived();
  auto [source, target] = schema_pair();
  const auto step = compile_step(source, target, upgrade).value();
  const auto removed_path = path({"player", "removed"});
  auto broken = caors::replace_path(old, removed_path, caors::value{123}).value();
  auto error = step.migrate(broken);
  REQUIRE_FALSE(error);
  CHECK(error.error().cause == ser::errc::invalid_type);
  CHECK(error.error().type == stats_guid);
  CHECK(caors::read_path(broken, error.error().path).value() == caors::value{123});
  CHECK(caors::read_path(old, removed_path).value() == caors::value{true});
  const auto field = caors::record_field{"score", caors::value{7}};
  auto unknown =
      caors::value::record(stats_guid,
                           std::array{caors::record_field{"legacy_score", caors::value{8}}, field})
          .value();
  auto wrong = caors::replace_path(old, path({"player"}), unknown).value();
  auto unexpected_field = step.migrate(wrong);
  REQUIRE_FALSE(unexpected_field);
  CHECK(unexpected_field.error().cause == ser::errc::invalid_field);
  auto missing = caors::value::record(stats_guid, {}).value();
  auto incomplete = step.migrate(caors::replace_path(old, path({"player"}), missing).value());
  REQUIRE_FALSE(incomplete);
  REQUIRE(incomplete.error().path.size() == 2);
  CHECK(std::get<caors::property_step>(incomplete.error().path.back()).name == "legacy_score");
  CHECK_FALSE(step.migrate(unknown));
  CHECK_FALSE(step.migrate(old, {.max_nodes = 4}));
  CHECK_FALSE(step.migrate(old, {.max_depth = 2}));
  CHECK(step.migrate(old, {.max_nodes = 5, .max_depth = 3}));
}

TEST_CASE("缺失的可选字段可独立映射路径，递归记录沿实际值终止", "[serialization][migration]") {
  const std::array<ser::schema_node, 2> source{
      ser::schema_record{stats_guid, 1, {{"child", 0}, {"old", 1}}}, kind::uint64};
  const std::array<ser::schema_node, 2> target{
      ser::schema_record{stats_guid, 2, {{"child", 0}, {"new", 1}}}, kind::uint64};
  const auto step = compile_step(source, target, {stats_guid, 1, 2, {{"old", "new"}}}).value();
  const auto empty = caors::value::record(stats_guid, {}).value();
  const auto parent =
      caors::value::record(stats_guid, std::array{caors::record_field{"child", empty}}).value();
  auto output = step.migrate(parent);
  REQUIRE(output);
  CHECK(output->as_record() == parent.as_record());
  auto result = step.migrate_path(path({"child", "old"}));
  REQUIRE(result.status == ser::path_mapping_status::remapped);
  CHECK(std::get<caors::property_step>(result.path.back()).name == "new");
  CHECK_FALSE(caors::read_path(*output, result.path));
}
struct team_save {
  std::vector<stats> players;
};

TEST_CASE("玩家序列按原下标迁移元素字段并恢复当前存档", "[serialization][migration]") {
  auto [source, target] = schema_pair();
  for (auto* nodes : {&source, &target}) {
    std::get<ser::schema_record>(nodes->front()).fields = {{"players", nodes->size(), true}};
    nodes->emplace_back(ser::schema_sequence{1, caors::sequence_mode::positional});
  }
  auto build = [&] { return compile_step(source, target, upgrade); };
  const auto step = build().value();
  auto save_with = [](caors::sequence_mode mode, std::span<const caors::sequence_element> items) {
    return caors::value::record(save_guid,
                                std::array{caors::record_field{
                                    "players", caors::value::sequence(mode, items).value()}})
        .value();
  };
  const auto positional = caors::sequence_mode::positional;
  auto score_path = path({"players"});
  score_path.emplace_back(caors::index_step{2});
  auto element_path = score_path;
  score_path.emplace_back(caors::property_step{"legacy_score"});
  const auto mapped = step.migrate_path(score_path);
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  REQUIRE(mapped.path.size() == 3);
  CHECK(std::get<caors::index_step>(mapped.path[1]).index == 2);
  CHECK(std::get<caors::property_step>(mapped.path[2]).name == "score");

  SECTION("一次迁移保留三个不同分数及其顺序") {
    caors::vector<caors::sequence_element> items;
    for (int score : {12, 48, 77}) {
      auto player =
          caors::value::record(stats_guid,
                               std::array{caors::record_field{"legacy_score", caors::value{score}}})
              .value();
      items.push_back({{}, player});
    }
    auto old = save_with(positional, items);
    auto current = step.migrate(old, {.max_nodes = 8, .max_depth = 4});
    REQUIRE(current);
    CHECK(caors::read_path(*current, mapped.path).value() == caors::value{77});
    CHECK(caors::read_path(old, score_path).value() == caors::value{77});
    CHECK_FALSE(caors::read_path(*current, score_path));

    meta::registry_builder types;
    REQUIRE(types.type<stats>(caors::stable_type_id{stats_guid})
                .metadata(ser::record{ser::record_policy::all})
                .property<&stats::score>("score")
                .commit()
                .ok());
    REQUIRE(types.type<team_save>(caors::stable_type_id{save_guid})
                .metadata(ser::record{ser::record_policy::all})
                .property<&team_save::players>("players")
                .commit()
                .ok());
    const auto registry = types.build().value();
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<team_save>(ser::plan_operation::restore_into).ok());
    const auto frozen = plans.build().value();
    const auto type = registry.resolve<team_save>();
    team_save game;
    REQUIRE(frozen.find(type).value().restore_into(meta::make_any_ref(type, game), *current));
    REQUIRE(game.players.size() == 3);
    CHECK(game.players[0].score == 12);
    CHECK(game.players[1].score == 48);
    CHECK(game.players[2].score == 77);

    for (auto limits : {ser::migration_limits{7, 4}, ser::migration_limits{8, 3}}) {
      auto failure = step.migrate(old, limits);
      REQUIRE_FALSE(failure);
      CHECK(caors::read_path(old, failure.error().path));
    }
    auto broken = caors::replace_path(old, element_path, caors::value{false}).value();
    auto failure = step.migrate(broken);
    REQUIRE_FALSE(failure);
    CHECK(failure.error().cause == ser::errc::invalid_type);
    CHECK(caors::read_path(broken, failure.error().path).value() == caors::value{false});
  }
  SECTION("空序列保留原节点，下标只在具体存档上检查") {
    auto empty = save_with(positional, {});
    CHECK(step.migrate(empty).value().as_record() == empty.as_record());
    CHECK_FALSE(caors::read_path(empty, mapped.path));
    CHECK(step.migrate_path(element_path).status == ser::path_mapping_status::unchanged);
    CHECK(step.migrate_path(path({"players", "legacy_score"})).status ==
          ser::path_mapping_status::unresolved);
    auto removed = element_path;
    removed.emplace_back(caors::property_step{"removed"});
    CHECK(step.migrate_path(removed).status == ser::path_mapping_status::removed);
    element_path[1] = caors::identity_step{stats_guid};
    CHECK(step.migrate_path(element_path).status == ser::path_mapping_status::unresolved);
    CHECK_FALSE(step.migrate(save_with(caors::sequence_mode::identified, {})));
  }
  SECTION("元素契约参与快照校验") {
    std::get<ser::schema_sequence>(target.back()).element = 2;
    CHECK_FALSE(build());
    std::get<ser::schema_sequence>(source.back()).element = source.size();
    CHECK_FALSE(ser::data_schema::build(source));
  }
  SECTION("标量序列验证元素并复用原节点") {
    std::get<ser::schema_sequence>(source.back()).element =
        std::get<ser::schema_sequence>(target.back()).element = 2;
    const auto scalar = build().value();
    auto old = save_with(positional, std::array{caors::sequence_element{{}, caors::value{5}}});
    CHECK(scalar.migrate(old).value().as_record() == old.as_record());
    CHECK(scalar.migrate_path(score_path).status == ser::path_mapping_status::unresolved);
    CHECK_FALSE(scalar.migrate(
        save_with(positional, std::array{caors::sequence_element{{}, caors::value{false}}})));
  }
}
struct squad {
  std::vector<squad> children;
  std::uint32_t score{};
  float speed{};
  double time{};
};

TEST_CASE("离线记录契约保留递归元素和精确标量，独立于注册代寿命", "[serialization][migration]") {
  auto exported = [] {
    meta::registry_builder types;
    REQUIRE(types.type<squad>(caors::stable_type_id{save_guid})
                .metadata(ser::record{.version = 4})
                .property<&squad::children>("children")(ser::field{.required = true})
                .property<&squad::score>("score")(ser::field{.name = "points"})
                .property<&squad::speed>("speed")(ser::field{})
                .property<&squad::time>("time")(ser::field{})
                .commit()
                .ok());
    const auto registry = types.build().value();
    ser::plan_set_builder plans{registry};
    REQUIRE(plans.add_root<squad>(ser::plan_operation::capture | ser::plan_operation::restore_into)
                .ok());
    const auto frozen = plans.build().value();
    const auto type = registry.resolve<squad>();
    const auto plan = frozen.find(type).value();
    squad root{{squad{{squad{{}, 37, 1.5f, 2.5}}, 23}}, 11};
    auto captured = plan.capture(meta::make_any_ref(type, root)).value();
    auto full = plan.export_schema().value();
    CHECK(full.validate(captured).value() == ser::validation_status::complete);
    auto text = ser::json::encode(full, captured).value();
    squad restored{};
    REQUIRE(plan.restore_into(meta::make_any_ref(type, restored),
                              ser::json::decode(full, text).value()));
    REQUIRE(restored.children.size() == 1);
    REQUIRE(restored.children.front().children.size() == 1);
    CHECK(restored.children.front().children.front().score == 37);
    CHECK_FALSE(plan.capture(meta::make_any_ref(type, root), {.max_depth = 2}));
    return full;
  }();
  const auto nodes = exported.nodes();
  const auto& root = std::get<ser::schema_record>(nodes[exported.root()]);
  CHECK(root.type == save_guid);
  CHECK(root.version == 4);
  REQUIRE(root.fields.size() == 4);
  const auto& children = root.fields.front();
  CHECK(children.name == "children");
  CHECK(children.required);
  CHECK(std::get<ser::schema_sequence>(nodes[children.child]).element == exported.root());
  CHECK(root.fields[1].name == "points");
  CHECK_FALSE(root.fields[1].required);
  CHECK(std::get<kind>(nodes[root.fields[1].child]) == kind::uint64);
  CHECK(std::get<kind>(nodes[root.fields[2].child]) == kind::float32);
  CHECK(std::get<kind>(nodes[root.fields[3].child]) == kind::float64);
}

struct partial_stats {
  std::optional<int> optional_score;
  std::array<int, 3> scores{};
};
struct partial_save {
  partial_stats player;
};

TEST_CASE("完整快照保留未版本化记录、可空字段和定长序列", "[serialization][migration]") {
  meta::registry_builder types;
  REQUIRE(types.type<partial_stats>(caors::stable_type_id{stats_guid})
              .metadata(ser::record{ser::record_policy::all})
              .property<&partial_stats::optional_score>("optional_score")
              .property<&partial_stats::scores>("scores")
              .commit()
              .ok());
  REQUIRE(types.type<partial_save>(caors::stable_type_id{save_guid})
              .metadata(ser::record{ser::record_policy::all, 4})
              .property<&partial_save::player>("player")
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<partial_save>().ok());
  REQUIRE(plans.add_root<int>().ok());
  auto frozen = plans.build().value();
  auto schema = frozen.find(registry.resolve<partial_save>()).value().export_schema().value();
  auto nodes = schema.nodes();
  const auto& root = std::get<ser::schema_record>(nodes[schema.root()]);
  REQUIRE(root.fields.size() == 1);
  const auto& nested = std::get<ser::schema_record>(nodes[root.fields.front().child]);
  CHECK(nested.version == 0);
  REQUIRE(nested.fields.size() == 2);
  CHECK(std::holds_alternative<ser::schema_optional>(nodes[nested.fields[0].child]));
  CHECK(std::get<ser::schema_sequence>(nodes[nested.fields[1].child]).extent == 3);
  auto scalar = frozen.find(registry.resolve<int>()).value().export_schema().value();
  CHECK(std::get<kind>(scalar.nodes()[scalar.root()]) == kind::int64);
}

TEST_CASE("相邻链显式拆分和转换，保留扩展字段，回调先于代码所有者析构",
          "[serialization][migration]") {
  using enum ser::path_mapping_status;
  auto snapshot = [](unsigned version, caors::vector<ser::schema_field> fields) {
    std::array<ser::schema_node, 4> nodes{
        ser::schema_record{stats_guid, version, std::move(fields)}, kind::int64, kind::uint64,
        kind::string};
    return ser::data_schema::build(nodes).value();
  };
  std::array schemas{
      snapshot(1, {{"packed", 1, true}, {"extension", 3, true}}),
      snapshot(2, {{"major", 2, true}, {"minor", 2, true}, {"extension", 3, true}}),
      snapshot(3, {{"version", 2, true}, {"minor", 2, true}, {"extension", 3, true}})};
  auto source = ser::json::decode(schemas[0], R"({"packed":42,"extension":"future"})").value();
  auto original = source;
  bool destroyed_while_loaded = false;
  std::weak_ptr<int> lifetime;
  {
    auto owner = std::make_shared<int>(1);
    lifetime = owner;
    std::array revisions{ser::record_revision{stats_guid, 1, 2},
                         ser::record_revision{stats_guid, 2, 3, {{"major", "version"}}}};
    auto& split = revisions[0];
    auto token = std::shared_ptr<int>(owner.get(),
                                      [&](int*) { destroyed_while_loaded = !lifetime.expired(); });
    split.transform = [token](const caors::value& input) -> result<caors::value> {
      (void)token;
      const auto n = *input.find_field("packed")->content.get_if<std::int64_t>();
      if (n < 0)
        return caors::unexpected{caors::error{ser::errc::invalid_argument}};
      const auto v = static_cast<std::uint64_t>(n);
      std::array fields{record_field{"major", caors::value{v / 10}},
                        record_field{"minor", caors::value{v % 10}},
                        *input.find_field("extension")};
      return caors::value::record(stats_guid, fields);
    };
    token.reset();
    CHECK_FALSE(ser::record_migration::build(schemas, std::span{revisions}.first(1)));
    {
      auto missing_path = ser::record_migration::build(schemas, revisions, owner).value();
      CHECK(missing_path.migrate_path(path({"packed"})).status == unresolved);
      split.transform_path = [](auto) { return ser::path_migration_result{remapped, {}}; };
      auto empty = ser::record_migration::build(schemas, revisions, owner).value();
      CHECK(empty.migrate_path(path({"packed"})).status == unresolved);
    }
    split.transform_path = [](std::span<const value_step> tail) {
      if (std::get<property_step>(tail.front()).name == "packed")
        return ser::path_migration_result{remapped, path({"major"})};
      return ser::path_migration_result{unchanged, {tail.begin(), tail.end()}};
    };
    auto chain = ser::record_migration::build(schemas, revisions, owner).value();
    split.transform = {};
    split.transform_path = {};
    owner.reset();
    REQUIRE_FALSE(lifetime.expired());
    auto migrated = chain.migrate(source);
    REQUIRE(migrated);
    auto mapped = chain.migrate_path(path({"packed"}));
    REQUIRE(mapped.status == remapped);
    CHECK(read_path(*migrated, mapped.path).value() == caors::value{4U});
    CHECK(read_path(*migrated, path({"minor"})).value() == caors::value{2U});
    CHECK(read_path(*migrated, path({"extension"})).value() == *caors::value::text("future"));
    auto invalid = replace_path(source, path({"packed"}), caors::value{-1}).value();
    CHECK_FALSE(chain.migrate(invalid));
    CHECK(read_path(invalid, path({"packed"})).value() == caors::value{-1});
    CHECK(source == original);
    CHECK_FALSE(destroyed_while_loaded);
  }
  CHECK(destroyed_while_loaded);
  CHECK(lifetime.expired());
}
} // namespace

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "caors/serialization.h"
#include <catch2/catch_all.hpp>
#include <limits>
#include <optional>

namespace {
using namespace caors;
struct wave {
  std::uint64_t seed = 7;
  std::optional<int> limit = 3;
};
struct encounter {
  wave spawn;
  std::vector<int> delays;
  int transient = 90;
};

TEST_CASE("同一冻结计划读写关卡配置 JSON 与 MessagePack", "[serialization][plan-io]") {
  namespace ser = caors::serialization;
  meta::registry_builder types;
  REQUIRE_FALSE(
      types.type<wave>(guid::literal("5f6bb23d-8d33-4845-99fa-ac066d0d6011"))
          .property<&wave::seed>("random_seed")(ser::field{.name = "seed", .required = true})
          .property<&wave::limit>("limit")(ser::field{})
          .metadata(ser::record{})
          .commit());
  REQUIRE_FALSE(types.type<encounter>(guid::literal("5f6bb23d-8d33-4845-99fa-ac066d0d6012"))
                    .property<&encounter::spawn>("spawn")(ser::field{.required = true})
                    .property<&encounter::delays>("delays")(ser::field{})
                    .property<&encounter::transient>("transient")
                    .metadata(ser::record{})
                    .commit());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE_FALSE(
      plans.add_root<encounter>(ser::plan_operation::capture | ser::plan_operation::restore_into));
  using groups = std::vector<std::vector<wave>>;
  REQUIRE_FALSE(
      plans.add_root<groups>(ser::plan_operation::capture | ser::plan_operation::restore_into));
  REQUIRE_FALSE(plans.add_root<std::optional<int>>(ser::plan_operation::capture |
                                                   ser::plan_operation::restore_into));
  REQUIRE_FALSE(
      plans.add_root<double>(ser::plan_operation::capture | ser::plan_operation::restore_into));
  REQUIRE_FALSE(plans.add_root<std::vector<bool>>(ser::plan_operation::capture |
                                                  ser::plan_operation::restore_into));
  auto compiled = plans.build();
  REQUIRE(compiled);
  auto plan = compiled->find(registry.resolve<encounter>()).value();
  encounter game;
  auto host = meta::make_any_ref(registry.resolve<encounter>(), game);
  constexpr std::string_view config = R"({"spawn":{"seed":18446744073709551615},"delays":[1,3]})";
  REQUIRE(ser::read_json_from(plan, game, config));
  CHECK(game.spawn.seed == std::numeric_limits<std::uint64_t>::max());
  CHECK(game.spawn.limit == 3);
  CHECK(game.delays == std::vector<int>{1, 3});
  REQUIRE(
      ser::read_json_from(plan, host, R"({"spawn":{"limit":null,"seed":18446744073709551615}})"));
  CHECK_FALSE(game.spawn.limit.has_value());
  auto json = ser::to_json(plan, std::as_const(game));
  REQUIRE(json);
  CHECK(*json == R"({"delays":[1,3],"spawn":{"limit":null,"seed":18446744073709551615}})");
  auto saved = plan.capture(host).value();

  SECTION("两种格式的节点支持独立遍历并拥有解析结果") {
    auto json_document = [&] {
      const auto text = ser::to_json(plan, game).value();
      return ser::open_json_reader(plan, text, {}).value();
    }();
    auto packed_document = [&] {
      const auto bytes = ser::to_messagepack(plan, game).value();
      return ser::open_messagepack_reader(plan, bytes.view(), {}).value();
    }();
    for (const auto* document : {json_document.get(), packed_document.get()}) {
      const auto root = document->root();
      const auto spawn = root.find("spawn");
      REQUIRE(spawn);
      const auto delays = root.find("delays");
      REQUIRE(delays);
      REQUIRE(delays->at(1));
      CHECK(*delays->at(1)->get_if<std::int64_t>() == 3);
      CHECK_FALSE(root.find("missing"));
      REQUIRE(spawn->find("limit"));
      CHECK(spawn->find("limit")->kind() == core::value_kind::null);
      CHECK(root.find("spawn")->record_type() == spawn->record_type());
      encounter restored;
      REQUIRE(plan.restore_into(meta::make_any_ref(plan.root_type(), restored), root));
      CHECK(restored.spawn.seed == game.spawn.seed);
      CHECK(restored.delays == game.delays);
    }
  }
  SECTION("原生宿主必须匹配冻结计划的根") {
    wave other;
    const auto written = ser::to_json(plan, other);
    REQUIRE_FALSE(written);
    CHECK(written.error().cause == ser::errc::invalid_type);
    const auto restored = ser::read_json_from(plan, other, config);
    REQUIRE_FALSE(restored);
    CHECK(restored.error().cause == ser::errc::invalid_type);
    CHECK(other.seed == 7);
  }

  SECTION("二进制后端通过同一组字段和策略恢复记录") {
    constexpr std::uint8_t fixture[] = {0x82, 0xa6, 'd',  'e',  'l',  'a',  'y',  's',  0x92, 1,
                                        3,    0xa5, 's',  'p',  'a',  'w',  'n',  0x82, 0xa5, 'l',
                                        'i',  'm',  'i',  't',  0xc0, 0xa4, 's',  'e',  'e',  'd',
                                        0xcf, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const auto bytes = std::as_bytes(std::span{fixture});
    auto encoded = ser::to_messagepack(plan, game);
    REQUIRE(encoded);
    CHECK(std::ranges::equal(encoded->view(), bytes));
    CHECK_FALSE(ser::to_messagepack(plan, host.as_const(), {.max_bytes = bytes.size() - 1}));
    CHECK_FALSE(ser::read_messagepack_from(plan, host, bytes, {.max_bytes = bytes.size() - 1}));
    CHECK_FALSE(ser::to_json(plan, host.as_const(), {.max_bytes = json->size() - 1}));
    CHECK_FALSE(ser::read_json_from(plan, host, *json, {.max_bytes = json->size() - 1}));
    CHECK(ser::read_json_from(plan, host, *json, {.max_bytes = json->size()}));
    CHECK(plan.capture(host).value() == saved);
    auto old_dom = ser::parse_messagepack(bytes);
    REQUIRE(old_dom);
    CHECK(ser::encode_messagepack(*old_dom).value() == *encoded);
    game = {};
    REQUIRE(ser::read_messagepack_from(plan, game, bytes));
    CHECK(plan.capture(host).value() == saved);
    CHECK(game.transient == 90);
  }

  SECTION("二进制解析检查整个输入，失败保留宿主") {
    auto read = [&](std::initializer_list<std::uint8_t> input,
                    ser::execution_options options = {}) {
      return ser::read_messagepack_from(
          plan, host, std::as_bytes(std::span{input.begin(), input.size()}), options);
    };
    const ser::execution_options tolerant{.ignore_unknown_fields = true};
    // 未知字段可以在记录任意位置，其整个载荷仍须符合格式和预算。
    REQUIRE(read({0x83, 0xa1, 'x',  0x91, 0x81, 1,   0xc0, 0xa5, 's',  'p', 'a', 'w',
                  'n',  0x81, 0xa4, 's',  'e',  'e', 'd',  5,    0xa1, 'y', 0xc3},
                 tolerant));
    CHECK(game.spawn.seed == 5);
    auto before = plan.capture(host).value();
    auto bad_field =
        read({0x81, 0xa5, 's', 'p', 'a', 'w', 'n', 0x81, 0xa4, 's', 'e', 'e', 'd', 0xa1, '?'});
    REQUIRE_FALSE(bad_field);
    CHECK(bad_field.error().path == base::vector<base::string>{"spawn", "seed"});
    CHECK_FALSE(read({0x81, 1, 2}));
    CHECK_FALSE(
        read({0x81, 0xa5, 's', 'p', 'a', 'w', 'n', 0x81, 0xa4, 's', 'e', 'e', 'd', 7, 0xc0}));
    CHECK_FALSE(read({0x81, 0xa1, 'x', 0x91, 0xc1}, tolerant));
    CHECK_FALSE(read({0x81, 0xa1, 'x', 0xa1, 0xff}, tolerant));
    CHECK_FALSE(read({0x81, 0xa1, 'x', 0xdd, 0xff, 0xff, 0xff, 0xff}, tolerant));
    CHECK_FALSE(
        read({0x81, 0xa1, 'x', 0x91, 0x91, 0xc0}, {.max_depth = 2, .ignore_unknown_fields = true}));
    CHECK_FALSE(
        read({0x81, 0xa1, 'x', 0x92, 1, 2}, {.max_nodes = 2, .ignore_unknown_fields = true}));
    CHECK_FALSE(read({0x81, 0xa5, 's', 'p', 'a',  'w', 'n', 0x82, 0xa4, 's',
                      'e',  'e',  'd', 1,   0xa4, 's', 'e', 'e',  'd',  2}));
    CHECK(plan.capture(host).value() == before);
  }

  SECTION("嵌套数组内的记录从最内层字段恢复") {
    auto group_type = registry.resolve<groups>();
    auto grouped = compiled->find(group_type).value();
    groups levels;
    auto ref = meta::make_any_ref(group_type, levels);
    REQUIRE(ser::read_json_from(grouped, ref, R"([[{"seed":5,"limit":1},{"seed":9}]])"));
    auto bytes = ser::to_messagepack(grouped, ref.as_const());
    REQUIRE(bytes);
    levels.clear();
    REQUIRE(ser::read_messagepack_from(grouped, ref, bytes->view()));
    REQUIRE(levels.size() == 1);
    REQUIRE(levels[0].size() == 2);
    CHECK(levels[0][0].limit == 1);
    CHECK(levels[0][1].seed == 9);
  }

  SECTION("配置中的双精度数值往返保留尾数") {
    auto type = registry.resolve<double>();
    auto numeric = compiled->find(type).value();
    double rate = 1.2345678901234567;
    const auto saved_rate = rate;
    auto ref = meta::make_any_ref(type, rate);
    auto text = ser::to_json(numeric, ref.as_const());
    REQUIRE(text);
    rate = 0;
    REQUIRE(ser::read_json_from(numeric, ref, *text));
    CHECK(rate == saved_rate);
  }

  SECTION("可选根直接读取数值和 null") {
    auto type = registry.resolve<std::optional<int>>();
    auto optional_plan = compiled->find(type).value();
    std::optional<int> count;
    auto ref = meta::make_any_ref(type, count);
    REQUIRE(ser::read_json_from(optional_plan, ref, "-8"));
    REQUIRE(count == -8);
    CHECK(ser::to_json(optional_plan, ref.as_const()).value() == "-8");
    REQUIRE(ser::read_json_from(optional_plan, ref, "  null\n"));
    auto bytes = ser::to_messagepack(optional_plan, ref.as_const());
    REQUIRE(bytes);
    count = 42;
    REQUIRE(ser::read_messagepack_from(optional_plan, ref, bytes->view()));
    CHECK_FALSE(count.has_value());
    const std::uint8_t trailing[] = {0xc0, 1};
    count = 42;
    CHECK_FALSE(ser::read_messagepack_from(optional_plan, ref, std::as_bytes(std::span{trailing})));
    CHECK(count == 42);
  }

  SECTION("位向量可以作为冻结计划的数组根") {
    const auto type = registry.resolve<std::vector<bool>>();
    auto bits = compiled->find(type).value();
    std::vector<bool> flags{true, false, true};
    auto ref = meta::make_any_ref(type, flags);
    auto text = ser::to_json(bits, ref.as_const());
    REQUIRE(text);
    CHECK(*text == "[true,false,true]");
    flags.clear();
    REQUIRE(ser::read_json_from(bits, ref, *text));
    CHECK(flags == std::vector<bool>{true, false, true});
  }

  SECTION("节点与容器预算同时约束读取和写出") {
    const ser::execution_options limits{.max_container_items = 1};
    CHECK_FALSE(ser::to_json(plan, host.as_const(), limits));
    CHECK_FALSE(ser::read_json_from(plan, host, config, limits));
    CHECK(plan.capture(host).value() == saved);
  }

  SECTION("解析或预检失败保留原配置和嵌套字段路径") {
    for (auto text :
         {R"({"delays":[2],"spawn":{}})", R"({"delays":[2],"spawn":{"seed":18446744073709551616}})",
          R"({"spawn":{"seed":"12"}})"}) {
      auto bad = ser::read_json_from(plan, host, text);
      REQUIRE_FALSE(bad);
      CHECK(bad.error().path == base::vector<base::string>{"spawn", "seed"});
      CHECK(plan.capture(host).value() == saved);
    }
    auto unknown = ser::read_json_from(plan, host, R"({"spawn":{"seed":5,"new":9}})");
    REQUIRE_FALSE(unknown);
    CHECK(unknown.error().path == base::vector<base::string>{"spawn", "new"});
    CHECK_FALSE(ser::read_json_from(plan, host, R"({"spawn":{"seed":1,"seed":2}})"));
    CHECK_FALSE(ser::read_json_from(plan, host, R"({"spawn":{"seed":2}} trailing)"));
    CHECK(plan.capture(host).value() == saved);
    REQUIRE(ser::read_json_from(plan, host, R"({"spawn":{"seed":5,"new":9}})",
                                {.ignore_unknown_fields = true}));
    CHECK(game.spawn.seed == 5);
  }
}
} // namespace

TEST_CASE("普通格式写出器保留浮点宽度并在 reset 后开始新根", "[serialization][plan-io]") {
  namespace ser = caors::serialization;
  ser::messagepack_writer bytes;
  REQUIRE_FALSE(bytes.write_f32(1.5f));
  REQUIRE(bytes.bytes().view().size() == 5);
  CHECK(bytes.bytes().view()[0] == std::byte{0xca});
  bytes.reset();
  REQUIRE_FALSE(bytes.write_f64(1.5));
  REQUIRE(bytes.bytes().view().size() == 9);
  CHECK(bytes.bytes().view()[0] == std::byte{0xcb});

  ser::json_writer text;
  REQUIRE_FALSE(text.begin_record({}, 3));
  REQUIRE_FALSE(text.field("z"));
  REQUIRE_FALSE(text.write_bool(true));
  REQUIRE_FALSE(text.field("a"));
  REQUIRE_FALSE(text.write_null());
  REQUIRE(text.field("z") == ser::errc::duplicate_name);
  CHECK(text.field("b") == ser::errc::duplicate_name);
  text.reset();
  REQUIRE_FALSE(text.begin_record({}, 0));
  REQUIRE_FALSE(text.end_record());
  CHECK(text.text() == "{}");
}

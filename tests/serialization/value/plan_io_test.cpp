// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/string_name.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization.h"
#include "caors/serialization/json/writer.h"
#include "caors/serialization/messagepack/writer.h"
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

TEST_CASE("冻结计划按映射名读写字段且不驻留该名称", "[serialization][plan-io]") {
  namespace ser = caors::serialization;
  constexpr auto key = "caors_wire_seed_not_interned";
  REQUIRE_FALSE(string_name::find(key));
  meta::registry_builder types;
  REQUIRE(types.type<wave>(stable_type_id::literal("5f6bb23d-8d33-4845-99fa-ac066d0d6011"))
              .property<&wave::seed>("random_seed")(ser::field{.name = key, .required = true})
              .metadata(ser::record{})
              .commit()
              .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(plans.add_root<wave>(ser::plan_operation::capture | ser::plan_operation::restore_into)
              .ok());
  auto compiled = plans.build();
  REQUIRE(compiled);
  const auto plan = compiled->find(registry.resolve<wave>()).value();
  const wave source{42, 3};
  auto json = ser::json::encode(plan, source);
  REQUIRE(json);
  CHECK(*json == R"({"caors_wire_seed_not_interned":42})");
  wave target;
  REQUIRE(ser::json::restore_into(plan, target, *json));
  CHECK(target.seed == 42);
  CHECK_FALSE(string_name::find(key));

  auto bytes = ser::messagepack::encode(plan, source);
  REQUIRE(bytes);
  target.seed = 0;
  REQUIRE(ser::messagepack::restore_into(plan, target, *bytes));
  CHECK(target.seed == 42);
  CHECK_FALSE(string_name::find(key));
}

TEST_CASE("同一冻结计划读写关卡配置 JSON 与 MessagePack", "[serialization][plan-io]") {
  namespace ser = caors::serialization;
  meta::registry_builder types;
  REQUIRE(types.type<wave>(caors::stable_type_id::literal("5f6bb23d-8d33-4845-99fa-ac066d0d6011"))
              .property<&wave::seed>("random_seed")(ser::field{.name = "seed", .required = true})
              .property<&wave::limit>("limit")(ser::field{})
              .metadata(ser::record{})
              .commit()
              .ok());
  REQUIRE(
      types.type<encounter>(caors::stable_type_id::literal("5f6bb23d-8d33-4845-99fa-ac066d0d6012"))
          .property<&encounter::spawn>("spawn")(ser::field{.required = true})
          .property<&encounter::delays>("delays")(ser::field{})
          .property<&encounter::transient>("transient")
          .metadata(ser::record{})
          .commit()
          .ok());
  auto registry = types.build().value();
  ser::plan_set_builder plans{registry};
  REQUIRE(
      plans.add_root<encounter>(ser::plan_operation::capture | ser::plan_operation::restore_into)
          .ok());
  using groups = std::vector<std::vector<wave>>;
  REQUIRE(plans.add_root<groups>(ser::plan_operation::capture | ser::plan_operation::restore_into)
              .ok());
  REQUIRE(plans
              .add_root<std::optional<int>>(ser::plan_operation::capture |
                                            ser::plan_operation::restore_into)
              .ok());
  REQUIRE(plans.add_root<double>(ser::plan_operation::capture | ser::plan_operation::restore_into)
              .ok());
  REQUIRE(plans
              .add_root<std::vector<bool>>(ser::plan_operation::capture |
                                           ser::plan_operation::restore_into)
              .ok());
  auto compiled = plans.build();
  REQUIRE(compiled);
  auto plan = compiled->find(registry.resolve<encounter>()).value();
  encounter game;
  auto host = meta::make_any_ref(registry.resolve<encounter>(), game);
  constexpr std::string_view config = R"({"spawn":{"seed":18446744073709551615},"delays":[1,3]})";
  REQUIRE(ser::json::restore_into(plan, game, config));
  CHECK(game.spawn.seed == std::numeric_limits<std::uint64_t>::max());
  CHECK(game.spawn.limit == 3);
  CHECK(game.delays == std::vector<int>{1, 3});
  REQUIRE(ser::json::restore_into(plan, host,
                                  R"({"spawn":{"limit":null,"seed":18446744073709551615}})"));
  CHECK_FALSE(game.spawn.limit.has_value());
  auto json = ser::json::encode(plan, std::as_const(game));
  REQUIRE(json);
  CHECK(*json == R"({"delays":[1,3],"spawn":{"limit":null,"seed":18446744073709551615}})");
  auto saved = plan.capture(host).value();

  SECTION("原生对象和逻辑值按同一契约交叉读写关卡配置") {
    const auto schema = plan.export_schema().value();
    const auto native_bytes = ser::messagepack::encode(plan, game).value();
    CHECK(ser::json::decode(schema, *json).value() == saved);
    CHECK(ser::messagepack::decode(schema, native_bytes.view()).value() == saved);

    const auto text = ser::json::encode(schema, saved).value();
    const auto bytes = ser::messagepack::encode(schema, saved).value();
    encounter from_text, from_bytes;
    REQUIRE(ser::json::restore_into(plan, from_text, text));
    REQUIRE(ser::messagepack::restore_into(plan, from_bytes, bytes.view()));
    CHECK(plan.capture(meta::make_any_ref(plan.root_type(), from_text)).value() == saved);
    CHECK(plan.capture(meta::make_any_ref(plan.root_type(), from_bytes)).value() == saved);
  }

  SECTION("两种格式的节点支持独立遍历并拥有解析结果") {
    auto json_document = [&] {
      const auto text = ser::json::encode(plan, game).value();
      return ser::json::open_reader(plan, text, {}).value();
    }();
    auto packed_document = [&] {
      const auto bytes = ser::messagepack::encode(plan, game).value();
      return ser::messagepack::open_reader(plan, bytes.view(), {}).value();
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
      CHECK(spawn->find("limit")->kind() == caors::value_kind::null);
      CHECK(root.find("spawn")->record_type() == spawn->record_type());
      encounter restored;
      REQUIRE(plan.restore_into(meta::make_any_ref(plan.root_type(), restored), root));
      CHECK(restored.spawn.seed == game.spawn.seed);
      CHECK(restored.delays == game.delays);
    }
  }
  SECTION("原生宿主必须匹配冻结计划的根") {
    wave other;
    const auto written = ser::json::encode(plan, other);
    REQUIRE_FALSE(written);
    CHECK(written.error().cause == ser::errc::invalid_type);
    const auto restored = ser::json::restore_into(plan, other, config);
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
    auto encoded = ser::messagepack::encode(plan, game);
    REQUIRE(encoded);
    CHECK(std::ranges::equal(encoded->view(), bytes));
    CHECK_FALSE(ser::messagepack::encode(plan, host.as_const(), {.max_bytes = bytes.size() - 1}));
    CHECK_FALSE(ser::messagepack::restore_into(plan, host, bytes, {.max_bytes = bytes.size() - 1}));
    CHECK_FALSE(ser::json::encode(plan, host.as_const(), {.max_bytes = json->size() - 1}));
    CHECK_FALSE(ser::json::restore_into(plan, host, *json, {.max_bytes = json->size() - 1}));
    CHECK(ser::json::restore_into(plan, host, *json, {.max_bytes = json->size()}));
    CHECK(plan.capture(host).value() == saved);
    auto old_dom = ser::messagepack::parse(bytes);
    REQUIRE(old_dom);
    CHECK(ser::messagepack::encode_plain(*old_dom).value() == *encoded);
    game = {};
    REQUIRE(ser::messagepack::restore_into(plan, game, bytes));
    CHECK(plan.capture(host).value() == saved);
    CHECK(game.transient == 90);
  }

  SECTION("二进制解析检查整个输入，失败保留宿主") {
    auto read = [&](std::initializer_list<std::uint8_t> input,
                    ser::execution_options options = {}) {
      return ser::messagepack::restore_into(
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
    CHECK(bad_field.error().path == caors::vector<caors::string>{"spawn", "seed"});
    auto truncated =
        read({0x81, 0xa5, 's', 'p', 'a', 'w', 'n', 0x81, 0xa4, 's', 'e', 'e', 'd', 0xcf});
    REQUIRE_FALSE(truncated);
    CHECK(truncated.error().offset == 13);
    CHECK(truncated.error().path == caors::vector<caors::string>{"spawn", "seed"});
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
    REQUIRE(ser::json::restore_into(grouped, ref, R"([[{"seed":5,"limit":1},{"seed":9}]])"));
    auto bytes = ser::messagepack::encode(grouped, ref.as_const());
    REQUIRE(bytes);
    levels.clear();
    REQUIRE(ser::messagepack::restore_into(grouped, ref, bytes->view()));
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
    auto text = ser::json::encode(numeric, ref.as_const());
    REQUIRE(text);
    rate = 0;
    REQUIRE(ser::json::restore_into(numeric, ref, *text));
    CHECK(rate == saved_rate);
  }

  SECTION("可选根直接读取数值和 null") {
    auto type = registry.resolve<std::optional<int>>();
    auto optional_plan = compiled->find(type).value();
    std::optional<int> count;
    auto ref = meta::make_any_ref(type, count);
    REQUIRE(ser::json::restore_into(optional_plan, ref, "-8"));
    REQUIRE(count == -8);
    CHECK(ser::json::encode(optional_plan, ref.as_const()).value() == "-8");
    REQUIRE(ser::json::restore_into(optional_plan, ref, "  null\n"));
    auto bytes = ser::messagepack::encode(optional_plan, ref.as_const());
    REQUIRE(bytes);
    count = 42;
    REQUIRE(ser::messagepack::restore_into(optional_plan, ref, bytes->view()));
    CHECK_FALSE(count.has_value());
    const std::uint8_t trailing[] = {0xc0, 1};
    count = 42;
    CHECK_FALSE(
        ser::messagepack::restore_into(optional_plan, ref, std::as_bytes(std::span{trailing})));
    CHECK(count == 42);
  }

  SECTION("位向量可以作为冻结计划的数组根") {
    const auto type = registry.resolve<std::vector<bool>>();
    auto bits = compiled->find(type).value();
    std::vector<bool> flags{true, false, true};
    auto ref = meta::make_any_ref(type, flags);
    auto text = ser::json::encode(bits, ref.as_const());
    REQUIRE(text);
    CHECK(*text == "[true,false,true]");
    flags.clear();
    REQUIRE(ser::json::restore_into(bits, ref, *text));
    CHECK(flags == std::vector<bool>{true, false, true});
  }

  SECTION("节点与容器预算同时约束读取和写出") {
    const ser::execution_options limits{.max_container_items = 1};
    CHECK_FALSE(ser::json::encode(plan, host.as_const(), limits));
    CHECK_FALSE(ser::json::restore_into(plan, host, config, limits));
    CHECK(plan.capture(host).value() == saved);
  }

  SECTION("解析或预检失败保留原配置和嵌套字段路径") {
    for (auto text :
         {R"({"delays":[2],"spawn":{}})", R"({"delays":[2],"spawn":{"seed":18446744073709551616}})",
          R"({"spawn":{"seed":"12"}})"}) {
      auto bad = ser::json::restore_into(plan, host, text);
      REQUIRE_FALSE(bad);
      CHECK(bad.error().path == caors::vector<caors::string>{"spawn", "seed"});
      CHECK(plan.capture(host).value() == saved);
    }
    auto unknown = ser::json::restore_into(plan, host, R"({"spawn":{"seed":5,"new":9}})");
    REQUIRE_FALSE(unknown);
    CHECK(unknown.error().path == caors::vector<caors::string>{"spawn", "new"});
    CHECK_FALSE(ser::json::restore_into(plan, host, R"({"spawn":{"seed":1,"seed":2}})"));
    CHECK_FALSE(ser::json::restore_into(plan, host, R"({"spawn":{"seed":2}} trailing)"));
    CHECK(plan.capture(host).value() == saved);
    REQUIRE(ser::json::restore_into(plan, host, R"({"spawn":{"seed":5,"new":9}})",
                                    {.ignore_unknown_fields = true}));
    CHECK(game.spawn.seed == 5);
  }
}
} // namespace

TEST_CASE("普通格式写出器保留浮点宽度并在 reset 后开始新根", "[serialization][plan-io]") {
  namespace ser = caors::serialization;
  ser::messagepack::writer bytes;
  REQUIRE(bytes.write_f32(1.5f).ok());
  REQUIRE(bytes.bytes().view().size() == 5);
  CHECK(bytes.bytes().view()[0] == std::byte{0xca});
  bytes.reset();
  REQUIRE(bytes.write_f64(1.5).ok());
  REQUIRE(bytes.bytes().view().size() == 9);
  CHECK(bytes.bytes().view()[0] == std::byte{0xcb});

  ser::json::writer text;
  REQUIRE(text.begin_record({}, 3).ok());
  REQUIRE(text.field("z").ok());
  REQUIRE(text.write_bool(true).ok());
  REQUIRE(text.field("a").ok());
  REQUIRE(text.write_null().ok());
  REQUIRE(text.field("z") == ser::errc::duplicate_name);
  CHECK(text.field("b") == ser::errc::duplicate_name);
  text.reset();
  REQUIRE(text.begin_record({}, 0).ok());
  REQUIRE(text.end_record().ok());
  CHECK(text.text() == "{}");
}

TEST_CASE("格式入口区分自描述 Value 与普通布尔值", "[serialization][plan-io]") {
  namespace json = caors::serialization::json;
  namespace mp = caors::serialization::messagepack;
  const caors::value value{true};

  const auto text = json::encode(value);
  REQUIRE(text);
  REQUIRE(json::decode(*text).value() == value);
  CHECK(json::parse("true").value() == value);
  CHECK_FALSE(json::decode("true"));

  const auto document = mp::encode(value);
  REQUIRE(document);
  CHECK(mp::decode(document->view()).value() == value);
  const auto plain = mp::encode_plain(value);
  REQUIRE(plain);
  REQUIRE(plain->view().size() == 1);
  CHECK(plain->view().front() == std::byte{0xc3});
  CHECK(mp::parse(plain->view()).value() == value);
  CHECK_FALSE(mp::decode(plain->view()));
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/canonical.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/record_migration.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = serialization;
using kind = caors::value_kind;
constexpr auto game = guid::literal("33178eb6-1db2-4937-9ba9-d24021e9cbda");
constexpr auto player = guid::literal("ce6fac4e-64aa-4d49-b8f8-eba0a6344f56");
TEST_CASE("历史快照从普通 JSON 迁移玩家字段与路径，无需注册原生类型", "[serialization][schema]") {
  auto snapshot = [](std::uint32_t version, caors::string name) {
    const std::array<ser::schema_node, 4> nodes{
        ser::schema_record{game, 4, {{"players", 1, true}}},
        ser::schema_sequence{2, caors::sequence_mode::positional},
        ser::schema_record{player, version, {{name, 3, true}}}, kind::int64};
    return ser::data_schema::build(nodes).value();
  };
  auto historic = snapshot(1, "points");
  auto current = snapshot(2, "score");
  auto doc = ser::encode_schema(historic).value();
  auto exported = ser::json::encode(doc).value();
  auto offline = ser::decode_schema(ser::json::decode(exported).value()).value();
  auto old = ser::json::decode(offline, R"({"players":[{"points":9223372036854775807}]})").value();
  auto step = ser::record_migration::build(
                  std::array{offline, current},
                  std::array{ser::record_revision{player, 1, 2, {{"points", "score"}}}})
                  .value();
  auto mapped = step.migrate_path(caors::value_path{
      caors::property_step{"players"}, caors::index_step{0}, caors::property_step{"points"}});
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  auto upgraded = step.migrate(old).value();
  CHECK(caors::read_path(upgraded, mapped.path).value() == caors::value{INT64_MAX});
  REQUIRE(current.validate(upgraded).value() == ser::validation_status::complete);
  CHECK(ser::json::encode(current, upgraded).value() ==
        R"({"players":[{"score":9223372036854775807}]})");
  for (std::string_view bad : {R"({})", R"({"players":null})", R"({"players":[{"score":9}]})",
                               R"({"players":[{"points":1,"points":2}]})",
                               R"({"players":[{"points":9223372036854775808}]})"})
    CHECK_FALSE(ser::json::decode(offline, bad));
}

TEST_CASE("独立契约保存固定长度、身份、别名、严格键和分支，完整往返普通 JSON",
          "[serialization][schema]") {
  const caors::vector<ser::schema_node> graph{
      ser::schema_record{
          game,
          2,
          {{"players", 1, true}, {"overrides", 4, true}, {"extra", 7, false}, {"bytes", 8, false}}},
      ser::schema_sequence{2, caors::sequence_mode::identified, 1},
      ser::schema_tagged{{{caors::scoped_tag{game, 0}, 3}}},
      ser::schema_enum{{"player"}, {{"hero", "player"}}},
      ser::schema_map{5, 6},
      kind::uint64,
      ser::schema_optional{3},
      ser::schema_opaque{false},
      kind::binary};
  auto schema = ser::data_schema::build(graph).value();
  auto opaque = schema.sub_schema(7).value();
  auto nested = caors::value::record(
                    {}, std::array{caors::record_field{"text", caors::value::text("long").value()}})
                    .value();
  auto limit = opaque.validate(nested, {.max_depth = 1});
  REQUIRE_FALSE(limit);
  CHECK(limit.error().node == 7);
  REQUIRE(limit.error().path.size() == 1);
  CHECK(std::get<caors::property_step>(limit.error().path.front()).name == "text");
  auto recovered = ser::decode_schema(ser::encode_schema(schema).value()).value();
  constexpr std::string_view input =
      R"({"players":[{"$id":"ce6fac4e-64aa-4d49-b8f8-eba0a6344f56","$value":{"$case":0,"$value":"hero"}}],"overrides":[[18446744073709551615,null]],"bytes":"AP8=","extra":{"$kind":"f32","$value":"+inf"}})";
  auto v = ser::json::decode(recovered, input);
  REQUIRE(v);
  CHECK(recovered.validate(*v).value() == ser::validation_status::contains_opaque);
  auto text = ser::json::encode(recovered, *v);
  REQUIRE(text);
  CHECK(text->find(R"("overrides":{"18446744073709551615":null})") != caors::string::npos);
  CHECK(ser::json::decode(schema, *text).value() == *v);
  const auto bytes = ser::messagepack::encode(schema, *v);
  REQUIRE(bytes);
  CHECK(ser::messagepack::decode(recovered, bytes->view()).value() == *v);
  auto saved = ser::messagepack::encode(ser::encode_schema(schema).value()).value();
  auto offline = ser::decode_schema(ser::messagepack::decode(saved.view()).value()).value();
  CHECK(offline.validate(*v).value() == ser::validation_status::contains_opaque);
  CHECK_FALSE(ser::json::decode(schema, input, {.max_nodes = 3}));
  CHECK_FALSE(ser::json::decode(schema, input, {.max_depth = 2}));
  CHECK_FALSE(ser::json::decode(schema, input, {.max_binary_bytes = 1}));
  CHECK_FALSE(ser::json::decode(schema, R"({"players":[],"overrides":[]})"));
  CHECK_FALSE(ser::data_schema::build(std::array<ser::schema_node, 1>{ser::schema_optional{0}}));
}

TEST_CASE("显式中间快照串联身份路径、严格键、分支与记录的局部版本", "[serialization][schema]") {
  auto snapshot = [](unsigned version, std::string_view field) {
    ser::schema_record leaf{player, version, {{caors::string{field}, 4, true}}};
    if (version >= 2)
      leaf.fields.push_back({"enabled", 5, true});
    caors::vector<ser::schema_node> graph{
        ser::schema_sequence{1, caors::sequence_mode::identified, 1},
        ser::schema_map{6, 2},
        ser::schema_tagged{{{caors::global_tag{player}, 3}}},
        leaf,
        kind::int64,
        kind::boolean,
        kind::string};
    return ser::data_schema::build(graph).value();
  };
  const std::array schemas{snapshot(1, "old"), snapshot(2, "points"), snapshot(3, "score")};
  const std::array steps{
      ser::record_revision{player, 1, 2, {{"old", "points"}}, {}, {{"enabled", caors::value{true}}}},
      ser::record_revision{player, 2, 3, {{"points", "score"}}}};
  const auto chain = ser::record_migration::build(schemas, steps).value();
  const auto source =
      ser::json::decode(
          schemas.front(),
          R"([{"$id":"33178eb6-1db2-4937-9ba9-d24021e9cbda","$value":{"hero":{"$type":"ce6fac4e-64aa-4d49-b8f8-eba0a6344f56","$value":{"old":77}}}}])")
          .value();
  auto current = chain.migrate(source);
  REQUIRE(current);
  caors::value_path old_path{
      caors::identity_step{game}, caors::key_step{caors::value::text("hero").value()},
      caors::tagged_step{caors::global_tag{player}}, caors::property_step{"old"}};
  auto mapped = chain.migrate_path(old_path);
  REQUIRE(mapped.status == ser::path_mapping_status::remapped);
  CHECK(caors::read_path(source, old_path).value() ==
        caors::read_path(*current, mapped.path).value());
  mapped.path.back() = caors::property_step{"enabled"};
  CHECK(caors::read_path(*current, mapped.path).value() == caors::value{true});
  old_path[1] = caors::key_step{caors::value{1}};
  CHECK(chain.migrate_path(old_path).status == ser::path_mapping_status::unresolved);
  CHECK_FALSE(ser::record_migration::build(std::array{schemas.front(), schemas.back()}, steps));
}

TEST_CASE("语义转换接管记录边界并重新验证输出", "[serialization][schema]") {
  const auto before =
      ser::data_schema::build(std::array<ser::schema_node, 2>{
                                  ser::schema_record{player, 1, {{"score", 1, true}}}, kind::int64})
          .value();
  const auto after = ser::data_schema::build(
                         std::array<ser::schema_node, 2>{
                             ser::schema_record{player, 2, {{"enabled", 1, true}}}, kind::boolean})
                         .value();
  const auto input = ser::json::decode(before, R"({"score":7})").value();
  ser::record_revision rule{player, 1, 2};
  rule.transform = [&](const caors::value&) -> result<caors::value> { return input; };
  const std::array schemas{before, after};
  auto compile = [&] { return ser::record_migration::build(schemas, std::span{&rule, 1}).value(); };
  CHECK_FALSE(compile().migrate(input));
  rule.transform = [](const caors::value& v) {
    return caors::value::record(
        player,
        std::array{caors::record_field{
            "enabled",
            caors::value{*v.as_record()->fields.front().content.get_if<std::int64_t>() > 0}}});
  };
  auto chain = compile();
  CHECK(ser::json::encode(after, chain.migrate(input).value()).value() == R"({"enabled":true})");
  CHECK(chain.migrate_path(caors::value_path{caors::property_step{"score"}}).status ==
        ser::path_mapping_status::unresolved);
}
} // namespace

TEST_CASE("离线 Schema 按位置区分布尔键与布尔值", "[serialization]") {
  using namespace caors::serialization;
  using kind = caors::value_kind;
  std::array<schema_node, 3> nodes{schema_map{1, 2}, kind::boolean, kind::string};
  CHECK_FALSE(data_schema::build(nodes));
  nodes[0] = schema_map{2, 1};
  REQUIRE(data_schema::build(nodes));
}

TEST_CASE("普通 JSON 映射的整数键使用精确十进制文本", "[serialization][schema]") {
  using namespace caors::serialization;
  using kind = caors::value_kind;
  const auto schema = [](kind key) {
    return data_schema::build(std::array<schema_node, 3>{schema_map{1, 2}, key, kind::null})
        .value();
  };
  const auto signed_map = schema(kind::int64);
  const auto unsigned_map = schema(kind::uint64);
  const auto v = json::decode(signed_map, "[[-9223372036854775808,null],[0,null]]");
  REQUIRE(v);
  const auto text = json::encode(signed_map, *v);
  REQUIRE(text);
  CHECK(*text == R"({"-9223372036854775808":null,"0":null})");
  CHECK(json::decode(signed_map, *text).value() == *v);
  CHECK_FALSE(json::decode(unsigned_map, R"({"-1":null})"));
  CHECK_FALSE(json::decode(unsigned_map, R"({"18446744073709551616":null})"));
  for (auto bad : {R"({"01":null})", R"({"-0":null})", R"({"+1":null})", R"({"1.0":null})",
                   R"({"9223372036854775808":null})", R"({"1":null,"\u0031":null})",
                   R"([["1",null]])", R"([[1,null,null]])"})
    CHECK_FALSE(json::decode(signed_map, bad));
  CHECK_FALSE(json::decode(schema(kind::string), R"([["a",null]])"));
  CHECK_FALSE(json::decode(signed_map, R"({"12":null})", {.max_string_bytes = 1}));
  CHECK_FALSE(json::encode(signed_map, *v, {.max_string_bytes = 1}));
  CHECK(json::encode(unsigned_map, json::decode(unsigned_map, "[]").value()).value() == "{}");
}

TEST_CASE("集合契约、普通格式和自描述文档均保留唯一键语义", "[serialization][set]") {
  namespace ser = caors::serialization;
  using namespace caors;
  using kind = caors::value_kind;
  const std::array<ser::schema_node, 2> nodes{kind::int64, ser::schema_set{0}};
  const auto schema = ser::data_schema::build(nodes, 1).value();
  const auto doc = ser::encode_schema(schema).value();
  CHECK(doc.as_sequence()->elements[1].content == value{2U});
  const auto recovered = ser::decode_schema(doc).value();
  const auto v = value::set(std::array{value{5}, value{-3}}).value();
  REQUIRE(recovered.validate(v));
  CHECK_FALSE(recovered.validate(value::map({}).value()));
  CHECK_FALSE(recovered.validate(value::sequence(sequence_mode::positional, {}).value()));
  CHECK_FALSE(
      ser::data_schema::build(std::array<ser::schema_node, 2>{ser::schema_set{1}, kind::boolean}));
  CHECK_FALSE(ser::data_schema::build(std::array<ser::schema_node, 1>{ser::schema_set{1}}));
  CHECK(ser::canonical_v1::fingerprint(schema).value() ==
        ser::canonical_v1::fingerprint(recovered).value());
  CHECK_FALSE(ser::canonical_v1::encode(v));
  CHECK(ser::json::encode(schema, v).value() == "[-3,5]");
  CHECK(ser::json::decode(schema, "[5,-3]").value() == v);
  CHECK_FALSE(ser::json::decode(schema, "[5,5]"));
  CHECK_FALSE(ser::json::decode(schema, "[5,-3]", {.max_nodes = 2}));
  CHECK_FALSE(ser::json::decode(schema, "[5,-3]", {.max_container_items = 1}));
  const auto plain = ser::messagepack::encode(schema, v).value();
  CHECK(ser::messagepack::decode(schema, plain.view()).value() == v);
  const std::array duplicate{std::byte{0x92}, std::byte{5}, std::byte{5}};
  CHECK_FALSE(ser::messagepack::decode(schema, duplicate));

  const auto empty = value::set({}).value();
  CHECK(ser::json::encode(schema, empty).value() == "[]");
  auto nested = value::record({}, std::array{record_field{"ids", v}}).value();
  for (const auto& item : {empty, v, nested}) {
    auto json = ser::json::encode(item).value();
    REQUIRE(json.find(R"("$version":2)") != caors::string::npos);
    CHECK(json.find(R"("$kind":"set")") != caors::string::npos);
    CHECK(ser::json::decode(json).value() == item);
    json[json.find(R"("$version":2)") + 11] = '1';
    CHECK_FALSE(ser::json::decode(json));
    const auto bytes = ser::messagepack::encode(item).value();
    CHECK(ser::messagepack::decode(bytes.view()).value() == item);
    auto view = bytes.view();
    caors::vector<std::byte> copy{view.begin(), view.end()};
    constexpr std::size_t version = 2 + std::string_view{"caors.value"}.size();
    REQUIRE(copy[version] == std::byte{2});
    copy[version] = std::byte{1};
    CHECK_FALSE(ser::messagepack::decode(copy));
  }
}

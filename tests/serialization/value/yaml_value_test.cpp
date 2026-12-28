// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json.h"
#include "caors/serialization/yaml.h"
#include <catch2/catch_all.hpp>

namespace {
namespace ser = caors::serialization;
namespace yaml = ser::yaml;
using kind = caors::value_kind;

TEST_CASE("YAML schema resolves plain text before inferring numbers", "[serialization][yaml]") {
  ser::schema_node nodes[] = {
      ser::schema_record{{}, 0, {{"name", 1, true}, {"hp", 2, true}, {"tags", 3}}}, kind::string,
      kind::int64, ser::schema_set{4}, kind::uint64};
  auto schema = ser::data_schema::build(nodes).value();
  for (auto name : {"0012", "true", "null", "123", "abc#def"}) {
    auto text = caors::string("name: ") + name + "\nhp: 23 # hp\n";
    auto data = yaml::decode(schema, text);
    REQUIRE(data);
    CHECK(*data->find_field("name")->content.as_string() == name);
    auto ordinary = yaml::encode(schema, *data);
    REQUIRE(ordinary);
    CHECK(yaml::decode(schema, *ordinary).value() == *data);
    CHECK_FALSE(yaml::decode(*ordinary));
    auto self = yaml::encode(*data);
    REQUIRE(self);
    CHECK(self->find("\"$version\": 1") != caors::string::npos);
    CHECK(yaml::decode(*self).value() == *data);
  }
  auto set = yaml::decode(schema, "name: 'a: b, c # d'\nhp: -1\ntags: [18446744073709551615, 2]");
  REQUIRE(set);
  auto self = yaml::encode(*set);
  REQUIRE(self);
  CHECK(self->find("\"$version\": 2") != caors::string::npos);
  CHECK(yaml::decode(*self).value() == *set);
  auto ordinary = yaml::encode(schema, *set).value();
  CHECK(yaml::decode(schema, ordinary).value() == *set);
  CHECK_FALSE(yaml::decode(schema, "name: x\nhp: 1\ntags: [2, 2]"));
  for (auto bad : {"0012", "'1'", "1.0", "true"}) {
    auto input = caors::string("\xef\xbb\xbfname: 中文\r\nhp: ") + bad;
    auto r = yaml::decode(schema, input);
    REQUIRE_FALSE(r);
    CHECK(r.error().offset == input.find(bad));
  }
}

TEST_CASE("YAML logical budgets and JSON output are independent", "[serialization][yaml]") {
  auto v = caors::value::text("a:b,c \"x\"\n").value();
  auto text = yaml::encode(v).value();
  CHECK(yaml::decode(text).value() == v);
  constexpr auto expected =
      R"({"$format":"caors.value","$version":1,"$value":{"$kind":"string","$value":"a:b,c \"x\"\n"}})";
  CHECK(ser::json::encode(v).value() == expected);
  CHECK_FALSE(yaml::encode(v, {.max_bytes = text.size() - 1}));
  CHECK_FALSE(yaml::decode(text, {.max_bytes = text.size() - 1}));
  CHECK_FALSE(yaml::decode(text, {.max_string_bytes = 2}));
  CHECK(yaml::decode(text, {.max_nodes = 1, .max_depth = 1, .max_container_items = 0}));
  CHECK_FALSE(yaml::decode("$format: caors.value\n$version: 3\n$value: {$kind: null}"));
}

TEST_CASE("YAML nested schema and canonical map keys", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_sequence{1, caors::sequence_mode::positional, {}},
                              ser::schema_record{{}, 0, {{"stats", 2, true}, {"desc", 3, true}}},
                              ser::schema_map{4, 3}, kind::string, kind::int64};
  auto s = ser::data_schema::build(nodes).value();
  auto v = yaml::decode(s, "- stats: {1: null, -2: true}\n  desc: |-\n    # text\n    next\n");
  REQUIRE(v);
  auto ordinary = yaml::encode(s, *v);
  REQUIRE(ordinary);
  CHECK(yaml::decode(s, *ordinary).value() == *v);
  CHECK(yaml::decode(yaml::encode(*v).value()).value() == *v);
  CHECK_FALSE(yaml::decode(s, "- stats: {01: bad}\n  desc: test"));
  CHECK_FALSE(yaml::decode(s, "- stats: {1: a, '1': b}\n  desc: test"));
}
}

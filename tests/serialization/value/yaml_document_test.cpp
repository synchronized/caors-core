// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/yaml/document.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = caors::serialization;
namespace yaml = ser::yaml;

TEST_CASE("YAML document tracks duplicate elements by operation", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_record{{}, 0, {{"items", 1, true}, {"hp", 3}}},
                              ser::schema_sequence{2, sequence_mode::positional, {}},
                              value_kind::string, value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  auto original =
      yaml::decode_document(schema, "# header\n\n# health\nhp: 10 # limit\nitems:\n  # first\n  - "
                                    "A # alpha\n  # second\n  - A # beta\n# tail\n");
  REQUIRE(original);
  auto before = yaml::encode(schema, *original).value();
  value_path items{property_step{"items"}};
  auto moved = original->apply(value_patch{{items, sequence_move{index_step{0}, 1}}});
  REQUIRE(moved);
  CHECK(moved->root() == original->root());
  auto text = yaml::encode(schema, *moved).value();
  CHECK(text.find("# second") < text.find("# first"));
  CHECK(text.find("# beta") < text.find("# alpha"));
  CHECK(text.starts_with("# header\n\n# health\n"));
  CHECK(text.ends_with("# tail\n"));
  auto reread = yaml::decode_document(schema, text);
  REQUIRE(reread);
  CHECK(yaml::encode(schema, *reread).value() == text);
  auto changed =
      moved->apply(value_patch{{items, sequence_remove{index_step{0}}},
                               {items, sequence_insert{0, {{}, value::text("B").value()}}},
                               {{property_step{"hp"}}, replace_value{value{90}}}});
  REQUIRE(changed);
  text = yaml::encode(schema, *changed).value();
  CHECK(text.find("# beta") == string::npos);
  CHECK(text.find("90 # limit") != string::npos);
  CHECK(text.find("\"B\"") < text.find("# alpha"));
  CHECK_FALSE(original->apply(value_patch{{items, sequence_remove{index_step{0}}},
                                          {items, sequence_remove{index_step{1}}}}));
  CHECK(yaml::encode(schema, *original).value() == before);
  auto rebuilt = original->apply(
      value_patch{{{}, record_remove{"hp"}}, {{}, record_insert{{"hp", value{10}}}}});
  REQUIRE(rebuilt);
  CHECK(yaml::encode(schema, *rebuilt)->find("# health") == string::npos);
  auto self = yaml::encode_block(original->root());
  REQUIRE(self);
  CHECK(yaml::decode(*self).value() == original->root());
  CHECK_FALSE(yaml::encode(schema, *original, {.max_bytes = before.size() - 1}));
}
TEST_CASE("YAML 首字段与文档头注分别跟踪", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_record{{}, 0, {{"a", 1}, {"b", 1}}}, value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  auto d = yaml::decode_document(schema, "# header\r\n\r\n# only a\r\na: 1\r\nb: 2\r\n");
  REQUIRE(d);
  auto next = d->apply(value_patch{{{}, record_remove{"a"}}});
  REQUIRE(next);
  auto text = yaml::encode(schema, *next).value();
  CHECK(text.starts_with("# header\n\n"));
  CHECK(text.find("only a") == string::npos);
  auto restored = yaml::decode_document(schema, text);
  REQUIRE(restored);
  REQUIRE(restored->annotations().size() == 1);
  CHECK(restored->annotations()[0].path.empty());
}

TEST_CASE("YAML 文档拒绝无法绑定的注释", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_map{1, 1}, value_kind::string};
  auto schema = ser::data_schema::build(nodes).value();
  auto text = "key: x # cannot bind";
  REQUIRE(yaml::decode(schema, text));
  auto doc = yaml::decode_document(schema, text);
  REQUIRE_FALSE(doc);
  CHECK(doc.error().cause == ser::errc::unsupported);
}
}

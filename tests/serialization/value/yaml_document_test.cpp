// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/yaml/document.h"
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = caors::serialization;
namespace yaml = ser::yaml;

TEST_CASE("空根集合展开后行尾注释仍属于文档", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_sequence{1, sequence_mode::positional, {}},
                              value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  auto doc = yaml::decode_document(schema, "# header\n[] # root\n").value();
  auto added = doc.apply(value_patch{{{}, sequence_insert{0, {{}, value{7}}}}}).value();
  auto text = yaml::encode(schema, added).value();
  CHECK(text == "# header\n# root\n\n- 7\n");
  auto saved = yaml::decode_document(schema, text).value();
  REQUIRE(saved.annotations().size() == 1);
  CHECK(saved.annotations()[0].path.empty());
  auto removed = saved.apply(value_patch{{{}, sequence_remove{index_step{0}}}}).value();
  CHECK(yaml::encode(schema, removed).value() == "# header\n# root\n[]\n");
}

TEST_CASE("嵌套集合尾注与下一个字段分离，清空后仍保留", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_record{{}, 0, {{"items", 1, true}, {"n", 2, true}}},
                              ser::schema_sequence{2, sequence_mode::positional, {}},
                              value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  auto input = "items:\n  - 1\n  # tail\n# next\nn: 2\n";
  auto doc = yaml::decode_document(schema, input).value();
  CHECK(yaml::decode(schema, input).value() == doc.root());
  auto text = yaml::encode(schema, doc).value();
  CHECK(text.find("  # tail\n# next\n") != string::npos);
  auto empty =
      doc.apply(value_patch{{{property_step{"items"}}, sequence_remove{index_step{0}}}}).value();
  auto saved = yaml::encode(schema, empty).value();
  CHECK(saved.find("[]\n  # tail\n# next\n") != string::npos);
  auto reread = yaml::decode_document(schema, saved).value();
  CHECK(yaml::encode(schema, reread).value() == saved);
}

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
  auto text = "{key: x} # cannot bind";
  REQUIRE(yaml::decode(schema, text));
  auto doc = yaml::decode_document(schema, text);
  REQUIRE_FALSE(doc);
  CHECK(doc.error().cause == ser::errc::unsupported);
}
TEST_CASE("YAML 乱序 Map 与 Set 按逻辑键保留注释", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_map{1, 2}, value_kind::int64, ser::schema_set{3},
                              value_kind::string};
  auto schema = ser::data_schema::build(nodes).value();
  auto d = yaml::decode_document(schema, "9: # nine\n  - Z # last\n  - A # first\n2: [] # two\n");
  REQUIRE(d);
  auto text = yaml::encode(schema, *d).value();
  CHECK(text.find("\"2\": [] # two") != string::npos);
  CHECK(text.find("\"9\": # nine") != string::npos);
  CHECK(text.find("\"A\" # first") != string::npos);
  CHECK(text.find("\"Z\" # last") != string::npos);
  auto a = value::text("A").value();
  value_path path{key_step{value{9}}};
  auto next = d->apply(value_patch{{path, set_remove{a}},
                                   {path, set_insert{a}},
                                   {{}, map_remove{value{2}}},
                                   {{}, map_insert{{value{2}, value::set({}).value()}}}});
  REQUIRE(next);
  CHECK(next->root() == d->root());
  text = yaml::encode(schema, *next).value();
  CHECK(text.find("# first") == string::npos);
  CHECK(text.find("# two") == string::npos);
  CHECK(text.find("\"Z\" # last") != string::npos);
  CHECK(yaml::decode_document(schema, text)->root() == d->root());
}

TEST_CASE("YAML 身份移动与包装注释", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_sequence{1, sequence_mode::identified, {}},
                              ser::schema_sequence{2, sequence_mode::positional, {}},
                              value_kind::string};
  auto schema = ser::data_schema::build(nodes).value();
  auto d = yaml::decode_document(schema, R"(# actor
- $id: 11111111-1111-4111-8111-111111111111 # id-one
  $value: # values
    - A # alpha
    - A # beta
- $id: 22222222-2222-4222-8222-222222222222
  $value: []
)");
  REQUIRE(d);
  identity_step id{guid::literal("11111111-1111-4111-8111-111111111111")};
  auto moved =
      d->apply(value_patch{{{}, sequence_move{id, 1}}, {{id}, sequence_move{index_step{0}, 1}}});
  REQUIRE(moved);
  auto text = yaml::encode(schema, *moved).value();
  CHECK(text.find("22222222") < text.find("# actor"));
  CHECK(text.find("11111111-1111-4111-8111-111111111111\" # id-one") != string::npos);
  CHECK(text.find("\"$value\": # values") != string::npos);
  CHECK(text.find("# beta") < text.find("# alpha"));
  auto parsed = yaml::decode_document(schema, text);
  REQUIRE(parsed);
  CHECK(yaml::encode(schema, *parsed).value() == text);
  auto erased = parsed->apply(value_patch{{{}, sequence_remove{id}}});
  REQUIRE(erased);
  CHECK(erased->annotations().empty());
}
TEST_CASE("YAML GUID Map 按键定位嵌套字段", "[serialization][yaml]") {
  ser::schema_node nodes[] = {ser::schema_map{1, 2}, value_kind::guid,
                              ser::schema_record{{}, 0, {{"hp", 3, true}}}, value_kind::int64};
  auto schema = ser::data_schema::build(nodes).value();
  auto source = R"(ffffffff-ffff-4fff-8fff-ffffffffffff:
  hp: 42 # boss
11111111-1111-4111-8111-111111111111:
  hp: 42 # hero
)";
  auto doc = yaml::decode_document(schema, source);
  REQUIRE(doc);
  auto boss = value{guid::literal("ffffffff-ffff-4fff-8fff-ffffffffffff")};
  auto changed =
      doc->apply(value_patch{{{key_step{boss}, property_step{"hp"}}, replace_value{value{99}}}});
  REQUIRE(changed);
  auto text = yaml::encode(schema, *changed).value();
  CHECK(text.find("99 # boss") != string::npos);
  CHECK(text.find("42 # hero") != string::npos);
  auto replaced = changed->apply(
      value_patch{{{key_step{boss}},
                   replace_value{read_path(doc->root(), value_path{key_step{boss}}).value()}}});
  REQUIRE(replaced);
  auto final_text = yaml::encode(schema, *replaced).value();
  CHECK(final_text.find("# boss") == string::npos);
  CHECK(final_text.find("42 # hero") != string::npos);
}
}

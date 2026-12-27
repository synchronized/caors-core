// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../../src/caors/serialization/yaml/syntax.h"
#include <catch2/catch_all.hpp>

namespace {
namespace syntax = caors::serialization::yaml::detail;
using syntax::parser;
using syntax::style;
TEST_CASE("YAML preserves syntax until schema resolution", "[serialization][yaml]") {
  auto root = parser(R"(actors:
  # 前置
  # 第二行
  - name: 0012
    pos: [1, {x: true, y: "true"}]
    desc: |
      # 正文
        abc
  - name: 'it''s # ok' # note
    desc: |-
      last
url: https://example.com/a#b
# 文末
)")
                  .read();
  REQUIRE(root);
  const auto& rows = root->children.at(1).children;
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].before.size() == 2);
  auto& fields = rows[0].children;
  CHECK(fields.at(1).text == "0012");
  auto& xy = fields.at(3).children.at(1).children;
  CHECK(xy.at(1).form == style::plain);
  CHECK(xy.at(3).form == style::quoted);
  CHECK(fields.at(5).text == "# 正文\n  abc\n");
  CHECK(rows[1].children.at(1).text == "it's # ok");
  CHECK(rows[1].children.at(1).side == "# note");
  CHECK(rows[1].children.at(3).text == "last");
  CHECK(root->children.at(3).text == "https://example.com/a#b");
  auto output = syntax::writer(4096).write(*root);
  REQUIRE(output);
  auto again = parser(*output).read();
  REQUIRE(again);
  CHECK(again->trailing.at(0) == "# 文末");
  CHECK(again->children.at(1).children.at(0).before == rows[0].before);
  CHECK(syntax::writer(output->size()).write(*again).value() == *output);
  CHECK_FALSE(syntax::writer(output->size() - 1).write(*again));
}
TEST_CASE("YAML rejects ambiguous input and reports duplicate key bytes", "[serialization][yaml]") {
  for (auto text :
       {"a: [1,]", "a: {x: 1, x: 2}", "a: [1, {y: 2]", "a: >\n  text", "a: |\n    abc\n  bad",
        "a:\n  - a\n   - b", "a: &x test", "a: [1, \"a]", "a: !tag foo", "---\na: b", "--- foo",
        "<<: *x", "a: \xff", "a:", "a:\n\t- x"}) {
    CAPTURE(text);
    CHECK_FALSE(parser(text).read());
  }
  std::string_view s = "\xef\xbb\xbf名字: 1\r\n\"名字\": 2";
  auto bad = parser(s).read();
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == caors::serialization::errc::duplicate_field);
  CHECK(bad.error().offset == s.find('"'));
}
TEST_CASE("YAML keeps collection comments and document tail separate", "[serialization][yaml]") {
  auto d = parser("items: [A, B] # list\n# end").read();
  REQUIRE(d);
  auto text = syntax::writer(128).write(*d);
  REQUIRE(text);
  auto r = parser(*text).read();
  REQUIRE(r);
  CHECK(r->children.at(1).side == "# list");
  CHECK(r->trailing.at(0) == "# end");
  CHECK_FALSE(parser("[]\nextra").read());
}
TEST_CASE("YAML applies syntax budgets", "[serialization][yaml]") {
  CHECK_FALSE(parser("[[]]", {.max_depth = 1}).read());
  CHECK_FALSE(parser("x: 1", {.max_nodes = 2}).read());
  CHECK_FALSE(parser("x: 1", {.max_bytes = 3}).read());
  CHECK_FALSE(parser("[1, 2]", {.max_container_items = 1}).read());
  CHECK_FALSE(parser("long", {.max_string_bytes = 3}).read());
}
}

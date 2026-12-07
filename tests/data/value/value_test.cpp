// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/value.h"
#include <array>
#include <catch2/catch_all.hpp>
#include <limits>

namespace {
using namespace caors::data;
using caors::identity::guid;

TEST_CASE("Core 值保留数值种类并规范化浮点相等与哈希", "[core]") {
  CHECK(value{2} != value{2U});
  CHECK(value{2.0f} != value{2.0});
  const value nan{std::numeric_limits<double>::quiet_NaN()};
  CHECK(nan == nan);
  CHECK(nan.hash() == value{-std::numeric_limits<double>::quiet_NaN()}.hash());
  CHECK(value{0.0}.hash() == value{-0.0}.hash());
}

TEST_CASE("记录复制未知字段并按名称排序，子句柄可独立持有", "[core]") {
  std::array fields{record_field{"z", value::text("last").value()}, record_field{"a", value{3}}};
  auto root = value::record({}, fields);
  REQUIRE(root);
  CHECK(root->as_record()->fields.front().name == "a");
  std::swap(fields[0], fields[1]);
  auto canonical = value::record({}, fields);
  REQUIRE(canonical);
  CHECK(*canonical == *root);
  CHECK(canonical->hash() == root->hash());
  auto held = *root;
  *root = root->as_record()->fields.back().content;
  REQUIRE(root->as_string());
  CHECK(*root->as_string() == "last");
  CHECK(held.as_record()->fields.size() == 2);
  fields[0].name = fields[1].name;
  CHECK_FALSE(value::record({}, fields));
}

TEST_CASE("身份序列、映射键和未知分支在发布前验证", "[core]") {
  constexpr auto id = guid::literal("74e22aca-64df-47f5-befe-5e61b8d73c21");
  std::array sequence{sequence_element{id, value{true}}, sequence_element{id, value{false}}};
  CHECK_FALSE(value::sequence(sequence_mode::identified, sequence));
  CHECK_FALSE(value::sequence(sequence_mode::positional, sequence));
  CHECK(*value::sequence(sequence_mode::positional, {}) !=
        *value::sequence(sequence_mode::identified, {}));
  std::array entries{map_entry{value{1}, value{}}, map_entry{value{1U}, value{}}};
  CHECK(value::map(entries));
  entries[1].key = value{1};
  CHECK_FALSE(value::map(entries));
  entries[1].content = value{true};
  entries[1].key = value{1U};
  REQUIRE(value::map(entries));
  for (bool flag : {false, true}) {
    entries[1].key = value{flag};
    CHECK_FALSE(value::map(entries));
  }
  entries[1].key = value{1.0};
  CHECK_FALSE(value::map(entries));
  auto tag = value::tagged(scoped_tag{id, 0}, value{});
  REQUIRE(tag);
  CHECK(tag->as_tagged()->content.kind() == value_kind::null);
  CHECK_FALSE(value::tagged(global_tag{}, value{}));
}
} // namespace

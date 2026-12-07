// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json/value.h"

#include <catch2/catch_all.hpp>
#include <limits>

namespace {
using namespace caors;
using data::value;

void check_node(const value& v, std::string_view expected) {
  auto text = caors::serialization::json::encode(v);
  REQUIRE(text);
  caors::containers::string document{R"({"$format":"caors.value","$version":1,"$value":)"};
  document.append(expected);
  document.push_back('}');
  CHECK(*text == document);
  auto restored = serialization::json::decode(document);
  REQUIRE(restored);
  CHECK(*restored == v);
}

TEST_CASE("自描述 JSON 保留标量宽度、整数边界、非有限数和转义", "[serialization]") {
  check_node(value{}, R"({"$kind":"null"})");
  check_node(value{true}, R"({"$kind":"bool","$value":true})");
  check_node(value{std::numeric_limits<std::uint64_t>::max()},
             R"({"$kind":"u64","$value":"18446744073709551615"})");
  check_node(value{std::numeric_limits<std::int64_t>::min()},
             R"({"$kind":"i64","$value":"-9223372036854775808"})");
  check_node(value{std::numeric_limits<float>::quiet_NaN()}, R"({"$kind":"f32","$value":"nan"})");
  check_node(value{-std::numeric_limits<double>::infinity()}, R"({"$kind":"f64","$value":"-inf"})");
  check_node(value{std::string_view{"\n\"\0", 3}}, R"({"$kind":"string","$value":"\n\"\u0000"})");
  check_node(value{guid{}}, R"({"$kind":"guid","$value":"00000000-0000-0000-0000-000000000000"})");
  std::array bytes{std::byte{0xff}, std::byte{0}};
  check_node(value{core::shared_byte_buffer::copy(bytes)}, R"({"$kind":"binary","$value":"/wA="})");
}

TEST_CASE("自描述 JSON 保留集合模式、键的类型与标签", "[serialization]") {
  constexpr auto id = guid::literal("78618fa3-3339-46df-a002-93245574c021");
  check_node(*value::sequence(data::sequence_mode::positional, {}),
             R"({"$kind":"sequence","$mode":"positional","$value":[]})");
  std::array elements{data::sequence_element{id, value{}}};
  check_node(
      *value::sequence(data::sequence_mode::identified, elements),
      R"({"$kind":"sequence","$mode":"identified","$value":[{"$id":"78618fa3-3339-46df-a002-93245574c021","$value":{"$kind":"null"}}]})");
  std::array entries{data::map_entry{value{7U}, value{false}}};
  check_node(
      *value::map(entries),
      R"({"$kind":"map","$value":[[{"$kind":"u64","$value":"7"},{"$kind":"bool","$value":false}]]})");
  check_node(
      *value::tagged(data::scoped_tag{id, 0}, value{}),
      R"({"$kind":"tagged","$domain":"78618fa3-3339-46df-a002-93245574c021","$case":0,"$value":{"$kind":"null"}})");
  check_node(
      *value::tagged(data::global_tag{id}, value{}),
      R"({"$kind":"tagged","$type":"78618fa3-3339-46df-a002-93245574c021","$value":{"$kind":"null"}})");
}

TEST_CASE("自描述 JSON 拒绝非法 UTF-8 及超预算输出", "[serialization]") {
  CHECK_FALSE(caors::serialization::json::encode(value{"\xff"}));
  std::array fields{data::record_field{"\xff", value{}}};
  CHECK_FALSE(caors::serialization::json::encode(*value::record({}, fields)));
  CHECK_FALSE(caors::serialization::json::encode(value{}, {.max_nodes = 0}));
  auto sample = caors::serialization::json::encode(value{});
  REQUIRE(sample);
  CHECK(caors::serialization::json::encode(value{}, {.max_bytes = sample->size()}));
  CHECK_FALSE(caors::serialization::json::encode(value{}, {.max_bytes = sample->size() - 1}));
  std::array elements{data::sequence_element{{}, value{}}};
  auto seq = value::sequence(data::sequence_mode::positional, elements);
  REQUIRE(seq);
  CHECK_FALSE(caors::serialization::json::encode(*seq, {.max_depth = 1}));
  CHECK_FALSE(caors::serialization::json::encode(*seq, {.max_nodes = 1}));
}
TEST_CASE("自描述 JSON 接受成员换序并严格校验信封、数值和编码", "[serialization]") {
  using serialization::json::decode;
  auto good = caors::serialization::json::decode(
      R"({"$value":{"$value":"7","$kind":"u64"},"$version":1,"$format":"caors.value"})");
  REQUIRE(good);
  CHECK(*good == value{7U});
  for (std::string_view payload :
       {R"({"$kind":"u64","$value":7})", R"({"$kind":"u64","$value":"18446744073709551616"})",
        R"({"$kind":"f32","$value":1e39})", R"({"$kind":"bool","$value":1})",
        R"({"$kind":"guid","$value":"bad"})", R"({"$kind":"null","$value":null})",
        R"({"$kind":"null","$kind":"null"})", R"({"$kind":"binary","$value":"AB=="})",
        R"({"$kind":"binary","$value":"=AAA"})",
        R"({"$kind":"record","$value":{"a":{"$kind":"null"},"a":{"$kind":"null"}}})",
        R"({"$kind":"map","$value":[[]]})",
        R"({"$kind":"sequence","$mode":"positional","$value":[null,]})",
        R"({"$kind":"sequence","$mode":"unknown","$value":[]})",
        R"({"$kind":"unknown","$value":[]})"}) {
    caors::containers::string doc{R"({"$format":"caors.value","$version":1,"$value":)"};
    doc.append(payload);
    doc.push_back('}');
    auto decoded = caors::serialization::json::decode(doc);
    REQUIRE_FALSE(decoded);
    CHECK(decoded.error().offset <= doc.size());
  }
  auto text = caors::serialization::json::encode(value{"abcdef"});
  REQUIRE(text);
  CHECK_FALSE(caors::serialization::json::decode(*text, {.max_string_bytes = 5}));
  CHECK_FALSE(caors::serialization::json::decode(*text, {.max_bytes = text->size() - 1}));
}
} // namespace

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"
#include <array>
#include <catch2/catch_all.hpp>
#include <limits>
#include <system_error>

namespace {
using namespace caors;
namespace ser = serialization;
using caors::value;
constexpr auto id = guid::literal("41763c2f-8a8e-4c4a-ba9e-34edbc7a3ea5");
TEST_CASE("自描述 MessagePack 保留全部逻辑种类和空容器身份", "[serialization][messagepack]") {
  const std::array bytes{std::byte{0}, std::byte{0xff}};
  const auto record =
      value::record(id, std::array{caors::record_field{"name", value::text("玩家").value()}})
          .value();
  const auto identified = value::sequence(caors::sequence_mode::identified,
                                          std::array{caors::sequence_element{id, record}})
                              .value();
  const auto mapping = value::map(std::array{caors::map_entry{value{1}, value{false}},
                                             caors::map_entry{value{1U}, value{true}}})
                           .value();
  for (const auto& v : {value{},
                        value{true},
                        value{INT64_MIN},
                        value{42},
                        value{42U},
                        value{UINT64_MAX},
                        value{-0.0f},
                        value{1.25},
                        value{std::numeric_limits<double>::infinity()},
                        value{std::numeric_limits<float>::quiet_NaN()},
                        value{id},
                        value::text("关卡").value(),
                        value{caors::shared_byte_buffer::copy(bytes)},
                        record,
                        identified,
                        mapping,
                        value::record({}, {}).value(),
                        value::sequence(caors::sequence_mode::identified, {}).value(),
                        value::sequence(caors::sequence_mode::positional, {}).value(),
                        value::tagged(caors::scoped_tag{id, 0}, identified).value(),
                        value::tagged(caors::global_tag{id}, mapping).value()}) {
    auto encoded = ser::messagepack::encode(v);
    REQUIRE(encoded);
    auto decoded = ser::messagepack::decode(encoded->view());
    REQUIRE(decoded);
    CHECK(*decoded == v);
    CHECK(ser::json::decode(ser::json::encode(*decoded).value()).value() == v);
    auto truncated = encoded->view().first(encoded->view().size() - 1);
    CHECK_FALSE(ser::messagepack::decode(truncated));
  }
}

TEST_CASE("自描述 MessagePack 固定版本字节与输入边界", "[serialization][messagepack]") {
  // ["caors.value", 1, [0, nil GUID, {"n": signed 7}]]
  const std::uint8_t golden[] = {0x93, 0xab, 'c',  'a', 'o',  'r', 's', '.', 'v', 'a', 'l',  'u',
                                 'e',  1,    0x93, 0,   0xd8, 1,   0,   0,   0,   0,   0,    0,
                                 0,    0,    0,    0,   0,    0,   0,   0,   0,   0,   0x81, 0xa1,
                                 'n',  0xd3, 0,    0,   0,    0,   0,   0,   0,   7};
  auto expected = std::as_bytes(std::span{golden});
  auto v = value::record({}, std::array{caors::record_field{"n", value{7}}}).value();
  REQUIRE(std::ranges::equal(ser::messagepack::encode(v).value().view(), expected));
  CHECK(ser::messagepack::decode(expected).value() == v);
  const auto too_large = std::make_error_code(std::errc::value_too_large);
  const auto nodes = ser::messagepack::encode(v, {.max_nodes = 1});
  REQUIRE_FALSE(nodes);
  CHECK(nodes.error() == too_large);
  CHECK(ser::messagepack::encode(v, {.max_nodes = 2}));
  const auto depth = ser::messagepack::decode(expected, {.max_depth = 1});
  REQUIRE_FALSE(depth);
  CHECK(depth.error().cause == ser::errc::recursion_limit);
  CHECK(ser::messagepack::decode(expected, {.max_depth = 2}));
  const auto bytes = ser::messagepack::decode(expected, {.max_bytes = expected.size() - 1});
  REQUIRE_FALSE(bytes);
  CHECK(bytes.error().cause == too_large);
  CHECK(ser::messagepack::decode(expected, {.max_bytes = expected.size()}));
  caors::byte_buffer trailing;
  trailing.append(expected);
  trailing.push_back(std::byte{0xc0});
  CHECK_FALSE(ser::messagepack::decode(trailing.view()));
  trailing[17] = std::byte{2};
  CHECK_FALSE(ser::messagepack::decode(trailing.view().first(expected.size())));
}
TEST_CASE("递归序列在约定的深度边界往返，两种格式拒绝再深一层", "[serialization][messagepack]") {
  // 一个序列节点引用自己，以空数组终止。
  const std::array<ser::schema_node, 1> graph{ser::schema_sequence{0}};
  auto schema = ser::data_schema::build(graph).value();
  value nested = value::sequence(caors::sequence_mode::positional, {}).value();
  for (std::size_t i = 1; i < 256; ++i)
    nested = value::sequence(caors::sequence_mode::positional,
                             std::array{caors::sequence_element{{}, nested}})
                 .value();
  const ser::value_format_limits limits{.max_depth = 256};
  auto bytes = ser::messagepack::encode(nested, limits);
  REQUIRE(bytes);
  REQUIRE(ser::messagepack::decode(bytes->view(), limits));
  auto plain = ser::messagepack::encode(schema, nested, limits);
  REQUIRE(plain);
  REQUIRE(ser::messagepack::decode(schema, plain->view(), limits));
  auto text = ser::json::encode(schema, nested, limits);
  REQUIRE(text);
  REQUIRE(ser::json::decode(schema, *text, limits));
  CHECK_FALSE(ser::messagepack::decode(bytes->view(), {.max_depth = 255}));
  CHECK_FALSE(ser::json::decode(schema, *text, {.max_depth = 255}));
}

} // namespace

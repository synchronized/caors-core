// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/canonical.h"
#include "caors/serialization/error.h"
#include "caors/serialization/messagepack/value.h"
#include <bit>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
namespace ser = caors::serialization;
namespace profile = ser::canonical;
std::string hex_bytes(std::span<const std::byte> input) {
  constexpr std::string_view digits = "0123456789abcdef";
  std::string out;
  for (auto b : input) {
    auto i = std::to_integer<unsigned>(b);
    out += digits[i >> 4];
    out += digits[i & 15];
  }
  return out;
}
std::string encoded(const value& input) {
  auto bytes = profile::encode(input);
  REQUIRE(bytes);
  auto restored = ser::messagepack::decode(bytes->view());
  REQUIRE(restored);
  CHECK(*restored == input);
  return hex_bytes(bytes->view());
}

TEST_CASE("规范编码固定浮点位并区分逻辑种类、身份和标记", "[serialization][canonical]") {
  const value nan{std::bit_cast<float>(std::uint32_t{0xffc00123})};
  CHECK(encoded(nan) == "93ab63616f72732e76616c756501ca7fc00000");
  CHECK(hex_bytes(ser::messagepack::encode(nan)->view()).ends_with("caffc00123"));
  CHECK(encoded(value{std::bit_cast<double>(std::uint64_t{0xfff8000000000001ULL})})
            .ends_with("cb7ff8000000000000"));
  CHECK(encoded(value{-0.0}) == "93ab63616f72732e76616c756501cb0000000000000000");
  CHECK(encoded(value{0.0F}) == encoded(value{-0.0F}));
  CHECK(encoded(value{0.0F}) != encoded(value{0.0}));
  CHECK(encoded(value{1}) != encoded(value{1U}));
  std::array keys{map_entry{value{1U}, value{false}}, map_entry{value{1}, value{true}}};
  auto original = encoded(*value::map(keys));
  std::swap(keys[0], keys[1]);
  CHECK(encoded(*value::map(keys)) == original);
  std::swap(keys[0].content, keys[1].content);
  CHECK(encoded(*value::map(keys)) != original);
  CHECK(encoded(*value::sequence(sequence_mode::identified, {})) !=
        encoded(*value::sequence(sequence_mode::positional, {})));
  constexpr auto id = guid::literal("78618fa3-3339-46df-a002-93245574c021");
  CHECK(encoded(*value::tagged(global_tag{id}, {})) !=
        encoded(*value::tagged(scoped_tag{id, 0}, {})));
  CHECK_FALSE(profile::encode(value{}, {.max_bytes = 1}));
}

TEST_CASE("规范编码保留集合种类并消除输入顺序差异", "[serialization][canonical]") {
  const auto empty = value::set({}).value();
  CHECK(encoded(empty) == "93ab63616f72732e76616c756502920590");
  CHECK(encoded(empty) != encoded(*value::map({})));
  CHECK(encoded(empty) != encoded(*value::sequence(sequence_mode::positional, {})));
  std::array items{value{2U}, value{1U}};
  const auto ids = value::set(items).value();
  std::swap(items[0], items[1]);
  CHECK(encoded(ids) == encoded(*value::set(items)));
  CHECK_FALSE(profile::encode(ids, {.max_nodes = 2}));
  auto nested =
      value::record({}, std::array{record_field{"ids", ids}, record_field{"x", value{-0.0}}});
  REQUIRE(nested);
  CHECK(encoded(*nested).starts_with("93ab63616f72732e76616c756502"));
  CHECK(encoded(*nested).ends_with("cb0000000000000000"));
}

TEST_CASE("规范契约忽略节点编号和不可达节点，保留递归和相同版本下的解释差异",
          "[serialization][canonical]") {
  using namespace caors::serialization;
  std::array<schema_node, 1> scalar{value_kind::boolean};
  CHECK(hex_bytes(*profile::fingerprint(*data_schema::build(scalar))) ==
        "f7313c05c5a1b776d61e35cf2c986825ee0bbf26b19c53bed74f1ddcdbae0937");
  constexpr auto id = guid::literal("78618fa3-3339-46df-a002-93245574c021");
  std::array<schema_node, 3> a{schema_record{id, 4, {{"name", 1, true}, {"children", 2, false}}},
                               value_kind::string, schema_sequence{0}};
  std::array<schema_node, 4> b{schema_sequence{2}, value_kind::int64,
                               schema_record{id, 4, {{"children", 0, false}, {"name", 3, true}}},
                               value_kind::string};
  auto first = data_schema::build(a);
  auto second = data_schema::build(b, 2);
  REQUIRE(first);
  REQUIRE(second);
  auto expected = profile::fingerprint(*first);
  REQUIRE(expected);
  CHECK_FALSE(profile::check_fingerprint(*second, *expected).failed());
  std::get<schema_record>(b[2]).fields[1].required = false;
  auto changed = data_schema::build(b, 2);
  REQUIRE(changed);
  CHECK(profile::check_fingerprint(*changed, *expected) == ser::errc::schema_mismatch);
}
TEST_CASE("契约摘要按标记排序，保留序列模式、定长和枚举别名", "[serialization][canonical]") {
  using namespace caors::serialization;
  constexpr auto domain = guid::literal("78618fa3-3339-46df-a002-93245574c021");
  std::array<schema_node, 3> nodes{
      schema_tagged{{{scoped_tag{domain, 3}, 1}, {scoped_tag{domain, 1}, 2}}}, schema_sequence{2},
      schema_enum{{"red", "blue"}, {{"r", "red"}}}};
  auto compute = [&] {
    auto schema = data_schema::build(nodes);
    REQUIRE(schema);
    auto digest = profile::fingerprint(*schema);
    REQUIRE(digest);
    return *digest;
  };
  auto initial = compute();
  auto& cases = std::get<schema_tagged>(nodes[0]).cases;
  std::swap(cases[0], cases[1]);
  CHECK(compute() == initial);
  auto& sequence = std::get<schema_sequence>(nodes[1]);
  sequence.extent = 3;
  CHECK(compute() != initial);
  sequence.extent.reset();
  sequence.mode = sequence_mode::identified;
  CHECK(compute() != initial);
  sequence.mode = sequence_mode::positional;
  std::get<schema_enum>(nodes[2]).aliases.clear();
  CHECK(compute() != initial);
}
} // namespace

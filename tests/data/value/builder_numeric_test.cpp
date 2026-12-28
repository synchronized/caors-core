// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/builder.h"
#include "caors/data/numeric.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

namespace {
using namespace caors;

TEST_CASE("普通序列的临时资源只承担值数组，发布后可释放", "[data][sequence][allocation]") {
  tracking_resource scratch, baseline;
  value published;
  {
    sequence_builder builder{sequence_mode::positional, &scratch};
    caors::vector<value> values{&baseline};
    for (int i = 0; i < 256; ++i) {
      REQUIRE(builder.append({{}, value{i}}));
      values.insert(values.end(), value{i});
    }
    REQUIRE(baseline.statistics().bytes_in_use > 0);
    CHECK(scratch.statistics().bytes_in_use == baseline.statistics().bytes_in_use);
    CHECK(scratch.statistics().peak_bytes_in_use == baseline.statistics().peak_bytes_in_use);
    CHECK_FALSE(builder.append({guid::literal("11111111-1111-4111-8111-111111111111"), value{}}));
    REQUIRE(builder.erase(0));
    REQUIRE(builder.insert(0, {{}, value{42}}));
    REQUIRE(builder.set(0, value{0}));
    published = std::move(builder).build().value();
    CHECK(published == value::sequence(values).value());
  }
  CHECK(scratch.statistics().bytes_in_use == 0);
  REQUIRE(published.as_sequence());
  REQUIRE(published.as_sequence()->size() == 256);
  CHECK((*published.as_sequence())[255] == value{255});
}

TEST_CASE("普通序列直接复制值，与 nil 身份输入具有相同语义", "[data][sequence]") {
  value input[] = {value{}, value{7}};
  const auto direct = value::sequence(input).value();
  input[1] = value{8};
  const sequence_element entries[] = {{{}, value{}}, {{}, value{7}}};
  const auto positional = value::sequence(sequence_mode::positional, entries).value();
  CHECK(direct == positional);
  CHECK(direct.hash() == positional.hash());
  CHECK(direct.as_sequence()->mode() == sequence_mode::positional);
  CHECK(value::sequence({}).value() == value::sequence(sequence_mode::positional, {}).value());
  CHECK(value::sequence({}).value() != value::sequence(sequence_mode::identified, {}).value());
}

TEST_CASE("序列只读查询区分空值、越界和身份模式", "[data][sequence]") {
  using range = decltype(std::declval<const value_sequence&>().values());
  static_assert(std::ranges::random_access_range<range>);
  static_assert(std::same_as<std::ranges::range_reference_t<range>, const value&>);
  const auto id = guid::literal("11111111-1111-4111-8111-111111111111");
  const auto other = guid::literal("22222222-2222-4222-8222-222222222222");
  for (auto mode : {sequence_mode::positional, sequence_mode::identified}) {
    const auto empty = value::sequence(mode, {}).value();
    REQUIRE(empty.as_sequence()->empty());
    CHECK(empty.as_sequence()->mode() == mode);
    CHECK_FALSE(empty.as_sequence()->at(0));
    CHECK_FALSE(empty.as_sequence()->identity_at(0));
    CHECK_FALSE(empty.as_sequence()->index_of(id));
    const bool ids = mode == sequence_mode::identified;
    const sequence_element entries[] = {{ids ? other : guid{}, value{}},
                                        {ids ? id : guid{}, value{7}}};
    auto owner = value::sequence(mode, entries).value();
    const auto* seq = owner.as_sequence();
    const auto values = seq->values();
    const auto copy = owner;
    owner = value{};
    REQUIRE(copy.as_sequence() == seq);
    REQUIRE(seq->size() == 2);
    REQUIRE(seq->at(0));
    CHECK(seq->at(0)->kind() == value_kind::null);
    CHECK_FALSE(seq->at(2));
    CHECK_FALSE(seq->identity_at(2));
    CHECK_FALSE(seq->index_of({}));
    CHECK(seq->identity_at(1) == entries[1].identity);
    CHECK(seq->index_of(id) == (ids ? std::optional<std::size_t>{1} : std::nullopt));
    std::size_t i = 0;
    for (const auto& item : values) {
      REQUIRE(i < seq->size());
      CHECK(&item == seq->at(i));
      CHECK(&item == &(*seq)[i]);
      CHECK(item == entries[i].content);
      ++i;
    }
    CHECK(i == seq->size());
  }
}

TEST_CASE("文本值与记录字段在进入 Data 时校验 UTF-8", "[data]") {
  static_assert(!std::is_constructible_v<value, std::string_view>);
  const auto invalid = caors::error{caors::errc::invalid_argument};
  using namespace std::string_view_literals;
  const auto name = "游\0戏"sv;
  auto text = value::text(name);
  REQUIRE(text);
  CHECK(*text->as_string() == name);
  CHECK(value::text(""));
  CHECK(value::map(std::array{map_entry{*text, value{}}}));

  record_builder builder;
  REQUIRE(builder.insert(name, value{7}));
  for (auto bad :
       {"\x80"sv, "\xc2"sv, "ok\0\xff"sv, "\xc0\xaf"sv, "\xed\xa0\x80"sv, "\xf4\x90\x80\x80"sv}) {
    CHECK(value::text(bad).error() == invalid);
    CHECK(value::record({}, std::array{record_field{caors::string{bad}, value{}}})
              .error() == invalid);
    CHECK(builder.insert(bad, value{1}).error() == invalid);
    CHECK(builder.set(bad, value{2}).error() == invalid);
  }
  auto result = std::move(builder).build();
  REQUIRE(result);
  REQUIRE(result->as_record()->fields.size() == 1);
  REQUIRE(result->find_field(name));
  CHECK(result->find_field(name)->content == value{7});
}

TEST_CASE("记录和映射构建器发布长期值，临时资源与输入名称可先释放", "[core]") {
  value output;
  constexpr std::string_view expected = "field-with-name-longer-than-inline-string-capacity";
  {
    caors::tracking_resource scratch;
    {
      const value_builder builders{&scratch};
      auto record = builders.record();
      std::string name(expected);
      REQUIRE(record.insert(name, value{1}));
      name.front() = '!';
      CHECK_FALSE(record.insert(expected, value{4}));
      CHECK_FALSE(record.set("missing", value{3}));
      CHECK_FALSE(record.erase("missing"));
      REQUIRE(record.set(expected, value{2}));
      auto map = builders.map();
      REQUIRE(map.insert(value{1}, value{3}));
      REQUIRE(map.insert(value{1U}, value{4}));
      CHECK_FALSE(map.insert(value{1U}, value{5}));
      CHECK_FALSE(map.insert(value{1.0}, value{}));
      REQUIRE(map.erase(value{1}));
      REQUIRE(map.set(value{1U}, value{5}));
      REQUIRE(record.insert("map", std::move(map).build().value()));
      REQUIRE(record.insert("temporary", value{}));
      REQUIRE(record.erase("temporary"));
      output = std::move(record).build().value();
    }
    CHECK(scratch.statistics().allocation_count > 0);
    CHECK(scratch.statistics().bytes_in_use == 0);
  }
  const auto& fields = output.as_record()->fields;
  REQUIRE(fields.size() == 2);
  CHECK(fields.front().name == expected);
  CHECK(fields.front().content == value{2});
  REQUIRE(fields.back().content.as_map()->entries.size() == 1);
  CHECK(fields.back().content.as_map()->entries.front().key == value{1U});
  CHECK(fields.back().content.as_map()->entries.front().content == value{5});
}

TEST_CASE("序列构建器检查身份且发布后保留空模式", "[core]") {
  constexpr auto id = caors::guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40309");
  auto seq = value_builder{}.sequence(sequence_mode::identified);
  CHECK_FALSE(seq.append({{}, value{7}}));
  REQUIRE(seq.append({id, value{7}}));
  CHECK_FALSE(seq.append({id, value{8}}));
  REQUIRE(seq.set(0, value{9}));
  CHECK_FALSE(seq.erase(1));
  auto published = std::move(seq).build().value();
  CHECK(published.as_sequence()->values().front() == value{9});
  CHECK(published.as_sequence()->identity_at(0) == id);
  auto empty = std::move(seq).build().value();
  CHECK(empty.as_sequence()->empty());
  CHECK(empty.as_sequence()->mode() == sequence_mode::identified);
}

TEST_CASE("精确数值转换校验整数端点、浮点有效位和非有限值", "[core]") {
  using i64 = std::int64_t;
  using u64 = std::uint64_t;
  CHECK(numeric_cast<std::int8_t>(value{127U}).value() == 127);
  CHECK(numeric_cast<std::int8_t>(value{128}).error() == numeric_errc::out_of_range);
  CHECK(numeric_cast<unsigned>(value{-1}).error() == numeric_errc::out_of_range);
  CHECK(numeric_cast<int>(value{-0.0}).value() == 0);
  CHECK(numeric_cast<int>(value{2.5}).error() == numeric_errc::fractional);
  CHECK(numeric_cast<int>(value{std::numeric_limits<double>::infinity()}).error() ==
        numeric_errc::nonfinite);
  CHECK(numeric_cast<u64>(value{std::numeric_limits<float>::quiet_NaN()}).error() ==
        numeric_errc::nonfinite);
  CHECK(numeric_cast<int>(value{true}).error() == numeric_errc::wrong_kind);
  CHECK(numeric_cast<int>(value::text("42").value()).error() == numeric_errc::wrong_kind);
  CHECK(numeric_cast<float>(value{(1U << 24) + 1}).error() == numeric_errc::precision_loss);
  CHECK(numeric_cast<float>(value{(1U << 24) + 2}).value() == 16777218.0F);
  CHECK(numeric_cast<double>(value{(std::numeric_limits<u64>::max)()}).error() ==
        numeric_errc::precision_loss);
  CHECK(numeric_cast<double>(value{(std::numeric_limits<i64>::min)()}).value() == -0x1p63);
  CHECK(numeric_cast<i64>(value{-0x1p63}).value() == (std::numeric_limits<i64>::min)());
  CHECK(numeric_cast<i64>(value{0x1p63}).error() == numeric_errc::out_of_range);
  CHECK(numeric_cast<u64>(value{0x1p64}).error() == numeric_errc::out_of_range);
  CHECK(numeric_cast<u64>(value{0x1.fffffffffffffp63}).value() ==
        (std::numeric_limits<u64>::max)() - 2047);
  CHECK(numeric_cast<float>(value{0x1p-150}).error() == numeric_errc::precision_loss);
  CHECK(numeric_cast<float>(value{0x1p-149}).value() == std::numeric_limits<float>::denorm_min());
  CHECK(numeric_cast<float>(value{0x1p128}).error() == numeric_errc::out_of_range);
}
} // namespace

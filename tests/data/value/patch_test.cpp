// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/patch.h"

#include <algorithm>
#include <array>
#include <limits>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors::data;
using caors::identity::guid;

constexpr auto a = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40301");
constexpr auto b = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40302");
constexpr auto c = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40303");

value ordered(sequence_mode mode, std::initializer_list<sequence_element> items) {
  return value::sequence(mode, {items.begin(), items.size()}).value();
}

TEST_CASE("差异预算按实际扫描与移动计费，失败后可重试", "[core]") {
  const value old{1}, next{2};
  auto denied = diff(old, next, {0});
  REQUIRE_FALSE(denied);
  CHECK(denied.error() == diff_errc::work_limit);
  REQUIRE(diff(old, next, {1})->size() == 1);
  REQUIRE(diff(old, old, {1})->empty());

  auto before = ordered(sequence_mode::identified, {{a, old}, {b, old}, {c, old}});
  auto after = ordered(sequence_mode::identified, {{c, next}, {b, old}, {a, old}});
  auto limited = diff(before, after, {12});
  REQUIRE_FALSE(limited);
  CHECK(limited.error() == diff_errc::work_limit);
  auto retry = diff(before, after, {64});
  REQUIRE(retry);
  REQUIRE(retry->size() == diff(before, after).size());
  REQUIRE(apply_patch(before, *retry).value() == after);

  auto positional = ordered(sequence_mode::positional, {{{}, old}, {{}, old}});
  auto changed = ordered(sequence_mode::positional, {{{}, next}, {{}, next}});
  CHECK_FALSE(diff(positional, changed, {6}));
  REQUIRE(diff(positional, changed, {7})->size() == 2);
}

TEST_CASE("共享子树和相邻叶生成单项补丁，工作额度仍覆盖比较和路径") {
  const auto shared = ordered(sequence_mode::positional, {{{}, value{17}}});
  const auto before = ordered(sequence_mode::positional, {{{}, shared}, {{}, value{1}}});
  const auto after = ordered(sequence_mode::positional, {{{}, shared}, {{}, value{2}}});
  CHECK_FALSE(diff(before, after, {5}));
  auto patch = diff(before, after, {6});
  REQUIRE(patch);
  REQUIRE(patch->size() == 1);
  CHECK(apply_patch(before, *patch).value() == after);
}

void check_roundtrip(const value& before, const value& after) {
  auto patch = diff(before, after);
  auto applied = apply_patch_with_inverse(before, patch);
  REQUIRE(applied);
  CHECK(applied->output == after);
  auto restored = apply_patch(after, applied->inverse);
  REQUIRE(restored);
  CHECK(*restored == before);
}

TEST_CASE("记录和映射补丁只在全批成功后交付新根与逆操作", "[core]") {
  auto map = value::map(std::array{map_entry{value{1}, value{3}}}).value();
  auto before = value::record(a, std::array{record_field{"map", map}}).value();
  value_path leaf{property_step{"map"}};
  value_patch patch{{{}, record_insert{{"new", value{true}}}},
                    {leaf, map_remove{value{1}}},
                    {leaf, map_insert{{value{1U}, value{4}}}},
                    {{property_step{"new"}}, replace_value{value{5}}},
                    {{}, record_remove{"new"}}};
  auto forward = apply_patch_with_inverse(before, patch);
  REQUIRE(forward);
  auto restored = apply_patch(forward->output, forward->inverse);
  REQUIRE(restored);
  CHECK(*restored == before);
  check_roundtrip(before, forward->output);

  patch.push_back({leaf, map_insert{{value{1U}, value{9}}}});
  auto bad = apply_patch_with_inverse(before, patch);
  REQUIRE_FALSE(bad);
  CHECK(bad.error().operation == 5);
  CHECK(bad.error().location.step == 1);
  CHECK(bad.error().location.reason == path_errc::duplicate);
  CHECK(before.as_record()->fields.front().content == map);
  patch.back() = {{property_step{"absent"}, key_step{value{1}}}, replace_value{value{}}};
  auto missing = apply_patch(before, patch);
  REQUIRE_FALSE(missing);
  CHECK(missing.error().location.step == 0);
}

TEST_CASE("移动下标按最终顺序解析，逆操作恢复删除时的实际元素", "[core]") {
  const auto before =
      ordered(sequence_mode::positional, {{{}, value{1}}, {{}, value{2}}, {{}, value{3}}});
  value_patch patch{{{}, sequence_move{index_step{0}, 2}},
                    {{}, sequence_remove{index_step{0}}},
                    {{}, sequence_insert{2, {{}, value{9}}}}};
  auto forward = apply_patch_with_inverse(before, patch);
  REQUIRE(forward);
  auto after = ordered(sequence_mode::positional, {{{}, value{3}}, {{}, value{1}}, {{}, value{9}}});
  CHECK(forward->output == after);
  auto restored = apply_patch(after, forward->inverse);
  REQUIRE(restored);
  CHECK(*restored == before);
  check_roundtrip(before, after);
  patch = {{{}, sequence_remove{identity_step{a}}}};
  CHECK_FALSE(apply_patch(before, patch));
  patch = {{{}, sequence_move{index_step{1}, 3}}};
  CHECK_FALSE(apply_patch(before, patch));
}

TEST_CASE("身份序列差异按 GUID 移动并独立更新内容", "[core]") {
  const auto before = ordered(sequence_mode::identified, {{a, value{1}}, {b, value{2}}});
  const auto after =
      ordered(sequence_mode::identified, {{b, value{22}}, {c, value{3}}, {a, value{1}}});
  auto patch = diff(before, after);
  REQUIRE(patch.size() == 3);
  const auto& move = std::get<sequence_move>(patch[0].action);
  CHECK(std::get<identity_step>(move.source).identity == b);
  CHECK(move.destination == 0);
  CHECK(std::holds_alternative<sequence_insert>(patch[1].action));
  REQUIRE(patch[2].path.size() == 1);
  CHECK(std::get<identity_step>(patch[2].path.front()).identity == b);
  check_roundtrip(before, after);
  check_roundtrip(after, before);
  CHECK(diff(after, after).empty());
  value_patch duplicate{{{}, sequence_insert{0, {b, value{}}}}};
  CHECK_FALSE(apply_patch(before, duplicate));

  std::array ids{a, b, c};
  do {
    auto sequence = ordered(sequence_mode::identified,
                            {{ids[0], value{7}}, {ids[1], value{8}}, {ids[2], value{9}}});
    check_roundtrip(after, sequence);
  } while (std::next_permutation(ids.begin(), ids.end()));
}

TEST_CASE("记录类型、序列模式与标记参与差异，同标记递归进入内容", "[core]") {
  auto old = ordered(sequence_mode::identified, {});
  auto next = ordered(sequence_mode::positional, {});
  auto before = value::tagged(global_tag{a}, old).value();
  auto after = value::tagged(global_tag{a}, next).value();
  auto patch = diff(before, after);
  REQUIRE(patch.size() == 1);
  REQUIRE(patch.front().path.size() == 1);
  CHECK(std::holds_alternative<tagged_step>(patch.front().path.front()));
  check_roundtrip(before, after);
  auto other_tag = value::tagged(scoped_tag{a, 0}, next).value();
  CHECK(diff(after, other_tag).front().path.empty());
  check_roundtrip(value::record(a, {}).value(), value::record(b, {}).value());
}
} // namespace

TEST_CASE("补丁校验观察当前候选值，失配撤回整批修改", "[core]") {
  using namespace caors::data;
  const auto root = value::record({}, std::array{record_field{"hp", value{10}}}).value();
  const value_path hp{property_step{"hp"}};
  value_patch patch{{hp, test_value{value{10}}}, {hp, replace_value{value{8}}},
                    {hp, test_value{value{8}}}};
  const auto applied = apply_patch_with_inverse(root, patch);
  REQUIRE(applied);
  REQUIRE(applied->inverse.size() == 1);
  CHECK(read_path(applied->output, hp).value() == value{8});
  CHECK(apply_patch(applied->output, applied->inverse).value() == root);

  patch.back().action = test_value{value{8U}};
  const auto mismatch = apply_patch(root, patch);
  REQUIRE_FALSE(mismatch);
  CHECK(mismatch.error().operation == 2);
  CHECK(mismatch.error().location.step == hp.size());
  CHECK(mismatch.error().location.reason == path_errc::value_mismatch);
  CHECK(read_path(root, hp).value() == value{10});
  patch.back().path = {property_step{"missing"}};
  const auto missing = apply_patch_with_inverse(root, patch);
  REQUIRE_FALSE(missing);
  CHECK(missing.error().location.step == 0);
  CHECK(missing.error().location.reason == path_errc::missing);
}

TEST_CASE("只读补丁保留节点共享并按浮点逻辑值校验", "[core]") {
  using namespace caors::data;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const auto root = value::record({}, std::array{record_field{"n", value{nan}},
                                                  record_field{"z", value{-0.f}}}).value();
  const value_patch patch{{{property_step{"n"}}, test_value{value{-nan}}},
                          {{property_step{"z"}}, test_value{value{0.f}}},
                          {{}, test_value{root}}};
  const auto applied = apply_patch_with_inverse(root, patch);
  REQUIRE(applied);
  CHECK(applied->inverse.empty());
  CHECK(applied->output.as_record() == root.as_record());
}

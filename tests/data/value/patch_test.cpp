// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/data/builder.h"
#include "caors/data/identified_sequence.h"
#include "caors/data/patch.h"
#include "caors/memory/tracking.h"

#include <algorithm>
#include <array>
#include <limits>
#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
using caors::guid;

constexpr auto a = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40301");
constexpr auto b = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40302");
constexpr auto c = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40303");

value ordered(sequence_mode mode, std::initializer_list<sequence_element> items) {
  return value::sequence(mode, {items.begin(), items.size()}).value();
}

TEST_CASE("身份差异交错插入与移动后仍按身份修改并可撤销", "[data][sequence]") {
  constexpr auto d = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40304");
  const auto before =
      ordered(sequence_mode::identified, {{a, value{1}}, {b, value{2}}, {c, value{3}}});
  const auto after = ordered(sequence_mode::identified,
                             {{d, value{4}}, {c, value{33}}, {a, value{11}}, {b, value{2}}});
  for (auto direction : {false, true}) {
    const auto& from = direction ? after : before;
    const auto& to = direction ? before : after;
    const auto patch = diff(from, to);
    auto applied = apply_patch_with_inverse(from, patch);
    REQUIRE(applied);
    CHECK(applied->output == to);
    CHECK(apply_patch(applied->output, applied->inverse).value() == from);
  }
}

TEST_CASE("身份序列重排和跨资源复制保留逻辑身份", "[data.anchor]") {
  tracking_resource first, second;
  {
    identified_sequence<int> items{allocator<int>{first}};
    REQUIRE(items.emplace(0, a, 1));
    auto* address = items.find(a);
    REQUIRE(items.emplace(0, b, 2));
    REQUIRE(items.move(a, 0));
    CHECK(items.find(a) == address);
    CHECK(items.identity_at(0) == a);
    identified_sequence<int> copy{items, allocator<int>{second}};
    CHECK(copy.find(a) != address);
    CHECK(*copy.find(a) == 1);
    CHECK(copy.find_index(b) == 1);
    CHECK(second.statistics().bytes_in_use > 0);
    REQUIRE(items.erase(a));
    CHECK_FALSE(items.find(a));
    CHECK(copy.identity_at(0) == a);
  }
  CHECK(first.statistics().bytes_in_use == 0);
  CHECK(second.statistics().bytes_in_use == 0);
}

#if CAORS_HAS_EXCEPTIONS
class sequence_resource final : public memory_resource {
public:
  int calls{}, fail_at{};
  tracking_resource upstream;

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (++calls == fail_at)
      throw std::bad_alloc{};
    return upstream.allocate(bytes, alignment);
  }
  void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
    upstream.deallocate(ptr, bytes, alignment);
  }
  bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }
};

TEST_CASE("身份序列首次插入逐点分配失败后回滚并允许重试", "[data.anchor]") {
  for (int n = 1;; ++n) {
    sequence_resource resource;
    bool success{};
    {
      identified_sequence<int> items{allocator<int>{resource}};
      resource.fail_at = resource.calls + n;
      try {
        success = items.emplace(0, a, 1);
        REQUIRE(success);
      } catch (const std::bad_alloc&) {
        CHECK(items.empty());
        CHECK_FALSE(items.find(a));
        CHECK_FALSE(items.find_index(a));
        REQUIRE(items.emplace(0, a, 2));
        CHECK(*items.find(a) == 2);
      }
    }
    CHECK(resource.upstream.statistics().bytes_in_use == 0);
    if (success) {
      CHECK(n > 2);
      break;
    }
  }
}
#endif

TEST_CASE("身份序列锚点按当前版本解析插入和移动，逆操作恢复原序列", "[data.anchor]") {
  using kind = sequence_anchor_kind;
  constexpr auto d = guid::literal("ea4c0db9-e89a-4a77-b538-3a24ebd40304");
  const auto before =
      ordered(sequence_mode::identified, {{a, value{1}}, {b, value{2}}, {c, value{3}}});
  const sequence_element added{d, value{4}};
  auto insert = make_sequence_insert(before, {kind::after, b}, added);
  REQUIRE(insert);
  CHECK(insert->index == 2);
  auto applied = apply_patch_with_inverse(before, value_patch{{{}, *insert}});
  REQUIRE(applied);
  CHECK(applied->output.as_sequence()->identity_at(2) == added.identity);
  CHECK((*applied->output.as_sequence())[2] == added.content);
  CHECK(apply_patch(applied->output, applied->inverse).value() == before);
  CHECK(make_sequence_insert(before, {kind::begin}, added)->index == 0);
  CHECK(make_sequence_insert(before, {kind::end}, added)->index == 3);
  CHECK(make_sequence_insert(ordered(sequence_mode::identified, {}), {kind::end}, added)->index ==
        0);

  auto check = [&](guid source, sequence_anchor anchor, std::size_t destination) {
    auto op = make_sequence_move(before, source, anchor);
    REQUIRE(op);
    CHECK(op->destination == destination);
    auto forward = apply_patch_with_inverse(before, value_patch{{{}, *op}});
    REQUIRE(forward);
    CHECK(forward->output.as_sequence()->identity_at(destination) == source);
    CHECK(apply_patch(forward->output, forward->inverse).value() == before);
  };
  check(a, {kind::before, c}, 1);
  check(a, {kind::after, c}, 2);
  check(c, {kind::before, a}, 0);
  check(c, {kind::after, a}, 1);
  check(b, {kind::after, a}, 1);
  check(b, {kind::before, c}, 1);
  check(b, {kind::begin}, 0);
  check(b, {kind::end}, 2);

  const sequence_anchor stable{kind::before, b};
  auto moved = make_sequence_move(before, b, {kind::end});
  REQUIRE(moved);
  auto reordered = apply_patch(before, value_patch{{{}, *moved}});
  REQUIRE(reordered);
  CHECK(make_sequence_insert(before, stable, added)->index == 1);
  CHECK(make_sequence_insert(*reordered, stable, added)->index == 2);
}

TEST_CASE("身份序列拒绝无效锚点及模式混用", "[data.anchor]") {
  using kind = sequence_anchor_kind;
  auto seq = ordered(sequence_mode::identified, {{a, value{1}}});
  const sequence_element item{b, value{2}};
  CHECK(make_sequence_move(seq, a, {kind::end})->destination == 0);
  CHECK(make_sequence_move(seq, b, {kind::begin}).error() == path_errc::missing);
  CHECK(make_sequence_move(seq, {}, {kind::end}).error() == path_errc::invalid_key);
  for (auto position : {kind::after, kind::before}) {
    CHECK(make_sequence_move(seq, a, {position, a}).error() == path_errc::invalid_key);
    CHECK(make_sequence_move(seq, a, {position, c}).error() == path_errc::missing);
    CHECK(make_sequence_insert(seq, {position, c}, item).error() == path_errc::missing);
    CHECK(make_sequence_insert(seq, {position}, item).error() == path_errc::invalid_key);
  }
  CHECK(make_sequence_insert(seq, {kind::end, a}, item).error() == path_errc::invalid_key);
  CHECK(make_sequence_insert(seq, {kind::begin}, {a, value{}}).error() == path_errc::duplicate);
  CHECK(make_sequence_insert(seq, {kind::begin}, {{}, value{}}).error() == path_errc::invalid_key);
  auto positional = ordered(sequence_mode::positional, {});
  CHECK(make_sequence_insert(positional, {kind::begin}, item).error() == path_errc::wrong_kind);
  CHECK(make_sequence_move(positional, a, {kind::end}).error() == path_errc::wrong_kind);
  CHECK(make_sequence_move(value{1}, a, {kind::end}).error() == path_errc::wrong_kind);
}

TEST_CASE("差异预算按实际扫描与移动计费，失败后可重试", "[core]") {
  const value old{1}, next{2};
  auto denied = diff(old, next, {0});
  REQUIRE_FALSE(denied);
  CHECK(denied.error() == diff_errc::work_limit);
  REQUIRE(diff(old, next, {1})->size() == 1);
  REQUIRE(diff(old, old, {1})->empty());
  CHECK(diff(old, old, {1}, 0)->empty());
  auto no_output = diff(old, next, {1}, 0);
  REQUIRE_FALSE(no_output);
  CHECK(no_output.error() == diff_errc::output_limit);

  auto before = ordered(sequence_mode::identified, {{a, old}, {b, old}, {c, old}});
  auto after = ordered(sequence_mode::identified, {{c, next}, {b, old}, {a, old}});
  auto limited = diff(before, after, {12});
  REQUIRE_FALSE(limited);
  CHECK(limited.error() == diff_errc::work_limit);
  auto retry = diff(before, after, {64});
  REQUIRE(retry);
  REQUIRE(retry->size() == diff(before, after).size());
  REQUIRE(apply_patch(before, *retry).value() == after);
  auto partial = diff(before, after, {64}, retry->size() - 1);
  REQUIRE_FALSE(partial);
  CHECK(partial.error() == diff_errc::output_limit);
  auto exact = diff(before, after, {64}, retry->size());
  REQUIRE(exact);
  auto result = apply_patch_with_inverse(before, *exact);
  REQUIRE(result);
  CHECK(apply_patch(after, result->inverse).value() == before);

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
  using namespace caors;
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
  using namespace caors;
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

TEST_CASE("集合按严格键排序，差异可逆且不能直接改写元素身份", "[data][set]") {
  using namespace caors;
  auto builder = value_builder{}.set();
  REQUIRE(builder.insert(value{2}));
  REQUIRE(builder.insert(value{1}));
  CHECK_FALSE(builder.insert(value{1}));
  CHECK_FALSE(builder.insert(value{false}));
  REQUIRE(builder.insert(value{1U}));
  REQUIRE(builder.erase(value{1U}));
  CHECK_FALSE(builder.erase(value{1U}));
  auto before = std::move(builder).build().value();
  auto same = value::set(std::array{value{1}, value{2}}).value();
  CHECK(before == same);
  CHECK(before.hash() == same.hash());
  CHECK_FALSE(value::set(std::array{value{1}, value{1}}));
  CHECK_FALSE(value::set(std::array{value{1.0}}));
  value_path path{key_step{value{1}}};
  CHECK(read_path(before, path).value() == value{1});
  CHECK_FALSE(read_path(before, value_path{index_step{0}}));
  CHECK_FALSE(replace_path(before, path, value{3}));
  auto after = value::set(std::array{value{3}, value{2}}).value();
  auto delta = diff(before, after);
  REQUIRE(delta.size() == 2);
  CHECK(std::holds_alternative<set_remove>(delta.front().action));
  CHECK(std::holds_alternative<set_insert>(delta.back().action));
  auto applied = apply_patch_with_inverse(before, delta).value();
  CHECK(applied.output == after);
  CHECK(apply_patch(after, applied.inverse).value() == before);
  CHECK_FALSE(apply_patch(before, value_patch{{{}, set_insert{value{2}}}}));
  CHECK_FALSE(apply_patch(before, value_patch{{{}, set_remove{value{3}}}}));
}

TEST_CASE("映射和集合路径按键种类精确匹配，缺失键不会选中后继", "[data][set]") {
  using namespace caors;
  std::array keys{value{3}, value{1U}, value{1}};
  std::array entries{map_entry{keys[0], value{30}}, map_entry{keys[1], value{10U}},
                     map_entry{keys[2], value{10}}};
  auto mapping = value::map(entries).value();
  auto members = value::set(keys).value();
  for (const auto& entry : entries) {
    value_path path{key_step{entry.key}};
    CHECK(read_path(mapping, path).value() == entry.content);
    CHECK(read_path(members, path).value() == entry.key);
  }
  for (const auto& key : {value{0}, value{2}, value{2U}}) {
    value_path path{key_step{key}};
    CHECK_FALSE(read_path(mapping, path));
    CHECK_FALSE(read_path(members, path));
  }
}

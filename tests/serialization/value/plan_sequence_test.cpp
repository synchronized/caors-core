// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/small_vector.h"
#include "caors/data/identified_sequence.h"
#include "caors/memory/tracking.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/error.h"
#include "caors/serialization/plan_set.h"

#include <algorithm>
#include <array>
#include <catch2/catch_all.hpp>
#include <deque>
#include <forward_list>
#include <list>
#include <string>
#include <vector>

namespace {
using namespace caors;
using namespace caors::serialization;

constexpr auto fixture_guid = guid::literal("769e0644-f4f7-492b-9c6e-287b764ae880");
struct item {
  explicit item(int n) : number(n) {}
  item(item&&) noexcept = default;
  item& operator=(item&&) noexcept = default;
  int number;
};
int calls = 0;
result<item> make_item(int n) {
  ++calls;
  if (n < 0)
    return caors::unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  return item{n};
}

meta::registry_ref types() {
  meta::registry_builder types;
  REQUIRE(types.type<item>(caors::stable_type_id{fixture_guid})
              .metadata(record{record_policy::all})
              .property<&item::number>("n")
              .factory<&make_item>(factory_binding{"n"})
              .commit()
              .ok());
  return types.build().value();
}
caors::value row(int n) {
  return caors::value::record(fixture_guid, std::array{caors::record_field{"n", caors::value{n}}})
      .value();
}
caors::value items(std::initializer_list<caors::value> values) {
  caors::vector<caors::sequence_element> seq;
  for (const auto& v : values)
    seq.push_back({{}, v});
  return caors::value::sequence(caors::sequence_mode::positional, seq).value();
}

TEST_CASE("显式序列映射的采集和恢复使用同一绑定", "[serialization]") {
  using native = std::array<int, 2>;
  using namespace meta::cap;
  auto binding = model<sequence, sequence_traits<native>>::make();
  binding.ops.element = [](const void* ptr, std::size_t i) noexcept -> const void* {
    return i < 2 ? &(*static_cast<const native*>(ptr))[1 - i] : nullptr;
  };
  binding.ops.mutable_element = [](void* ptr, std::size_t i) noexcept -> void* {
    return i < 2 ? &(*static_cast<native*>(ptr))[1 - i] : nullptr;
  };
  meta::registry_builder types;
  REQUIRE(types.type<native>(caors::stable_type_id{fixture_guid})
              .capability<sequence>(binding)
              .commit()
              .ok());
  auto registry = types.build().value();
  const auto type = registry.resolve<native>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(type, plan_operation::capture | plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  native values{1, 2};
  auto ref = meta::make_any_ref(type, values);
  CHECK(root.capture(ref).value() == items({caors::value{2}, caors::value{1}}));
  REQUIRE(root.restore_into(ref, items({caors::value{5}, caors::value{6}})));
  CHECK(values == native{6, 5});
  CHECK_FALSE(root.restore_into(ref, items({caors::value{7}})));
  CHECK(values == native{6, 5});
}

TEST_CASE("向量按完整序列构造只移动元素，恢复保留目标资源", "[serialization]") {
  using container = std::pmr::vector<item>;
  auto registry = types();
  auto native = registry.resolve<container>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(native, plan_operation::capture | plan_operation::construct |
                                    plan_operation::replace | plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  caors::tracking_resource scratch, output, target;
  auto options = execution_options{.scratch_resource = &scratch, .result_resource = &output};
  auto input = items({row(1), row(2)});
  auto value = root.construct(input, options);
  REQUIRE(value);
  CHECK(value->try_cast<const container>()->get_allocator().resource() == &output);
  auto captured = root.capture(value->borrow());
  REQUIRE(captured);
  CHECK(*captured == input);
  container dest(&target);
  dest.emplace_back(9);
  auto ref = meta::make_any_ref(native, dest);
  calls = 0;
  auto invalid = root.restore_into(ref, items({row(1), caors::value{2}}), options);
  REQUIRE_FALSE(invalid);
  CHECK(calls == 0);
  REQUIRE(invalid.error().path.size() == 1);
  CHECK(invalid.error().path.front() == "1");
  auto rejected = root.restore_into(ref, items({row(1), row(-1)}), options);
  CHECK_FALSE(rejected);
  REQUIRE(dest.size() == 1);
  CHECK(dest.front().number == 9);
  REQUIRE(root.restore_into(ref, input, options));
  CHECK(dest.get_allocator().resource() == &target);
  CHECK(dest.size() == 2);
  REQUIRE(root.replace(meta::value_ref::direct(ref), items({row(8)}), options));
  REQUIRE(dest.size() == 1);
  CHECK(dest.front().number == 8);
  CHECK(dest.get_allocator().resource() == &target);
  CHECK(scratch.statistics().bytes_in_use == 0);
}

TEST_CASE("拥有元素的序列按原顺序恢复，候选工厂失败时保留目标", "[serialization]") {
  auto registry = types();
  const auto input = items({row(4), row(1), row(4)});
  caors::tracking_resource target, output;

  auto check = [&]<typename C>(C& values) {
    const auto native = registry.resolve<C>();
    plan_set_builder builder{registry};
    REQUIRE(builder
                .add_root(native, plan_operation::capture | plan_operation::construct |
                                      plan_operation::restore_into)
                .ok());
    auto plans = builder.build().value();
    auto root = plans.find(native).value();
    auto ref = meta::make_any_ref(native, values);
    const execution_options options{.result_resource = &output};
    REQUIRE(root.restore_into(ref, input, options));
    CHECK(std::ranges::equal(values, std::array{4, 1, 4}, {}, &item::number));
    CHECK(values.get_allocator().resource() == &target);
    CHECK(root.capture(ref).value() == input);

    auto rejected = root.restore_into(ref, items({row(9), row(-1)}), options);
    REQUIRE_FALSE(rejected);
    REQUIRE(rejected.error().path.size() == 1);
    CHECK(rejected.error().path.front() == "1");
    CHECK(std::ranges::equal(values, std::array{4, 1, 4}, {}, &item::number));
    auto built = root.construct(input, options);
    REQUIRE(built);
    const auto* owned = built->template try_cast<const C>();
    REQUIRE(owned);
    CHECK(owned->get_allocator().resource() == &output);
    CHECK(root.capture(built->borrow()).value() == input);
    built->reset();
    REQUIRE(root.restore_into(ref, items({}), options));
    CHECK(values.empty());
    CHECK(output.statistics().bytes_in_use == 0);
  };

  std::pmr::deque<item> deque(&target);
  std::pmr::list<item> list(&target);
  std::pmr::forward_list<item> forward(&target);
  caors::small_vector<item, 2> small(target);
  check(deque);
  check(list);
  check(forward);
  check(small);
  auto type = registry.resolve<decltype(small)>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(type, plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(type).value();
  REQUIRE(root.restore_into(meta::make_any_ref(type, small), items({row(3)})));
  REQUIRE(small.uses_inline_storage());
  CHECK(small.front().number == 3);
}

struct copy_only_item {
  int number = 0;
  copy_only_item() = default;
  copy_only_item(const copy_only_item&) = default;
  copy_only_item(copy_only_item&&) = delete;
  copy_only_item& operator=(const copy_only_item&) = default;
};

TEST_CASE("small_vector 从候选恢复显式删除移动构造的内联元素", "[serialization]") {
  using container = caors::small_vector<copy_only_item, 2>;
  meta::registry_builder types;
  REQUIRE(types.type<copy_only_item>(caors::stable_type_id{fixture_guid})
              .metadata(record{record_policy::all})
              .property<&copy_only_item::number>("n")
              .commit()
              .ok());
  auto registry = types.build().value();
  auto native = registry.resolve<container>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  container values;
  REQUIRE(
      plans.find(native).value().restore_into(meta::make_any_ref(native, values), items({row(7)})));
  REQUIRE(values.size() == 1);
  CHECK(values.front().number == 7);
  CHECK(values.uses_inline_storage());
}

TEST_CASE("链表采集保留失败节点的下标", "[serialization]") {
  auto registry = types();
  std::forward_list<std::string> source{"a", "too long", "z"};
  auto native = registry.resolve<decltype(source)>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::capture).ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  auto failed = root.capture(meta::make_any_ref(native, source), {.max_string_bytes = 1});
  REQUIRE_FALSE(failed);
  CHECK(failed.error().cause.code() == std::make_error_code(std::errc::value_too_large));
  REQUIRE(failed.error().path.size() == 1);
  CHECK(failed.error().path.front() == "1");
}

struct roster {
  mutable unsigned reads{};
  unsigned writes{};
  std::vector<int> numbers{1, 2};
  const std::vector<int>& values() const {
    ++reads;
    return numbers;
  }
  void install(std::vector<int>&& next) {
    ++writes;
    numbers = std::move(next);
  }
};

TEST_CASE("记录内的集合 setter 接收完整候选，出错时报告字段和元素下标", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<roster>(caors::stable_type_id{fixture_guid})
              .metadata(record{record_policy::all})
              .property<&roster::values, &roster::install>("items")
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<roster>(plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto type = registry.resolve<roster>();
  auto root = plans.find(type).value();
  roster dest;
  auto ref = meta::make_any_ref(type, dest);
  auto data = [](caors::value seq) {
    return caors::value::record(fixture_guid,
                                std::array{caors::record_field{"items", std::move(seq)}})
        .value();
  };
  auto invalid = root.restore_into(ref, data(items({caors::value{3}, caors::value{false}})));
  REQUIRE_FALSE(invalid);
  REQUIRE(invalid.error().path.size() == 2);
  CHECK(invalid.error().path[0] == "items");
  CHECK(invalid.error().path[1] == "1");
  CHECK(dest.writes == 0);
  REQUIRE(root.restore_into(ref, data(items({caors::value{7}}))));
  CHECK(dest.reads == 0);
  CHECK(dest.writes == 1);
  REQUIRE(dest.numbers.size() == 1);
  CHECK(dest.numbers.front() == 7);
}

TEST_CASE("固定序列检查长度和模式，借用序列缺少默认持久化资格", "[serialization]") {
  using pair = std::array<int, 2>;
  auto registry = types();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<pair>(plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto native = registry.resolve<pair>();
  auto root = plans.find(native).value();
  pair dest{1, 2};
  auto ref = meta::make_any_ref(native, dest);
  CHECK_FALSE(root.restore_into(ref, items({caors::value{3}})));
  CHECK_FALSE(
      root.restore_into(ref, caors::value::sequence(caors::sequence_mode::identified, {}).value()));
  CHECK(dest[0] == 1);
  REQUIRE(root.restore_into(ref, items({caors::value{4}, caors::value{5}})));
  CHECK(dest[1] == 5);
  plan_set_builder borrowed{registry};
  REQUIRE(borrowed.add_root<std::span<int>>().ok());
  CHECK_FALSE(borrowed.build());
}

TEST_CASE("三维原生数组逐维恢复，形状或叶值错误在写入前报告下标", "[serialization]") {
  using cube = int[2][1][3];
  auto registry = types();
  auto native = registry.resolve<cube>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(native, plan_operation::capture | plan_operation::construct |
                                    plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  cube target{{{11, 12, 13}}, {{21, 22, 23}}};
  auto host = meta::make_any_ref(native, target);
  auto before = root.capture(host).value();
  auto first = items({caors::value{1}, caors::value{2}, caors::value{3}});
  auto second = items({caors::value{4}, caors::value{5}, caors::value{6}});
  auto plane = items({first});

  auto outer = root.restore_into(host, items({plane}));
  REQUIRE_FALSE(outer);
  CHECK(outer.error().cause == serialization::errc::invalid_argument);
  CHECK(outer.error().path.empty());
  auto middle = root.restore_into(host, items({plane, items({second, second})}));
  REQUIRE_FALSE(middle);
  CHECK(middle.error().cause == serialization::errc::invalid_argument);
  REQUIRE(middle.error().path.size() == 1);
  CHECK(middle.error().path[0] == "1");
  auto inner = root.restore_into(host, items({plane, items({items({caors::value{4}})})}));
  REQUIRE_FALSE(inner);
  CHECK(inner.error().cause == serialization::errc::invalid_argument);
  REQUIRE(inner.error().path.size() == 2);
  CHECK(inner.error().path[0] == "1");
  CHECK(inner.error().path[1] == "0");
  auto wrong = items({caors::value{4}, caors::value{5}, caors::value{false}});
  auto leaf = root.restore_into(host, items({plane, items({wrong})}));
  REQUIRE_FALSE(leaf);
  CHECK(leaf.error().cause == serialization::errc::invalid_type);
  REQUIRE(leaf.error().path.size() == 3);
  CHECK(leaf.error().path[0] == "1");
  CHECK(leaf.error().path[1] == "0");
  CHECK(leaf.error().path[2] == "2");
  CHECK(root.capture(host).value() == before);

  auto input = items({plane, items({second})});
  REQUIRE(root.restore_into(host, input));
  CHECK(std::ranges::equal(target[0][0], std::array{1, 2, 3}));
  CHECK(std::ranges::equal(target[1][0], std::array{4, 5, 6}));
  caors::tracking_resource output;
  auto built = root.construct(input, {.result_resource = &output});
  REQUIRE(built);
  REQUIRE(built->try_cast<const cube>());
  CHECK(root.capture(built->borrow()).value() == input);
  built->reset();
  CHECK(output.statistics().bytes_in_use == 0);
}

TEST_CASE("二维数组恢复容器叶值时保留每个目标元素的资源", "[serialization]") {
  using cell = std::pmr::vector<int>;
  using matrix = cell[2][1];
  auto registry = types();
  auto native = registry.resolve<matrix>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  caors::tracking_resource left, right, temporary;
  matrix target{{cell(&left)}, {cell(&right)}};
  auto input = items(
      {items({items({caors::value{1}})}), items({items({caors::value{2}, caors::value{3}})})});
  REQUIRE(root.restore_into(meta::make_any_ref(native, target), input,
                            {.result_resource = &temporary}));
  CHECK(std::ranges::equal(target[0][0], std::array{1}));
  CHECK(std::ranges::equal(target[1][0], std::array{2, 3}));
  CHECK(target[0][0].get_allocator().resource() == &left);
  CHECK(target[1][0].get_allocator().resource() == &right);
  CHECK(temporary.statistics().bytes_in_use == 0);
}

TEST_CASE("位向量计划采集和恢复布尔序列，失败保留原位与分配器", "[serialization]") {
  using bits = std::pmr::vector<bool>;
  auto registry = types();
  auto native = registry.resolve<bits>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(native, plan_operation::capture | plan_operation::construct |
                                    plan_operation::restore_into)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  caors::tracking_resource resource;
  bits target(&resource);
  auto host = meta::make_any_ref(native, target);
  auto input = items({caors::value{true}, caors::value{false}, caors::value{true}});
  REQUIRE(root.restore_into(host, input));
  CHECK(root.capture(host).value() == input);
  CHECK(target.get_allocator().resource() == &resource);
  auto bad = root.restore_into(host, items({caors::value{false}, caors::value{1}}));
  REQUIRE_FALSE(bad);
  REQUIRE(bad.error().path.size() == 1);
  CHECK(bad.error().path.front() == "1");
  CHECK(root.capture(host).value() == input);
  auto value = root.construct(input, {.result_resource = &resource});
  REQUIRE(value);
  REQUIRE(value->try_cast<const bits>());
  CHECK(*value->try_cast<const bits>() == target);
  CHECK(value->try_cast<const bits>()->get_allocator().resource() == &resource);
  REQUIRE(root.restore_into(host, items({})));
  CHECK(target.empty());
}
TEST_CASE("序列计划独立选择身份协议并保留 GUID 和顺序", "[serialization][capability]") {
  using container = caors::identified_sequence<int>;
  constexpr auto a = guid::literal("04b5cdec-ba91-4339-b4cf-1cdfca8eef4b");
  constexpr auto b = guid::literal("499718ae-67ea-49d4-8869-e61ed02752d7");
  auto registry = meta::registry_builder{}.build().value();
  auto native = registry.resolve<container>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::capture | plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  const auto input =
      caors::value::sequence(caors::sequence_mode::identified,
                             std::array{caors::sequence_element{b, caors::value{22}},
                                        caors::sequence_element{a, caors::value{11}}})
          .value();
  container dest;
  auto host = meta::make_any_ref(native, dest);
  REQUIRE(root.restore_into(host, input));
  REQUIRE(dest.size() == 2);
  CHECK(dest.identity_at(0) == b);
  CHECK(dest.identity_at(1) == a);
  CHECK(root.capture(host).value() == input);
  CHECK_FALSE(root.restore_into(host, items({})));
  CHECK(root.capture(host).value() == input);
}

} // namespace

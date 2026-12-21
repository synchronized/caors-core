// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/meta/cap/set.h"
#include "caors/meta/cap/set/model.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/json.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_set.h"
#include "caors/serialization/writer.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace {
using namespace caors;
using namespace caors::serialization;

constexpr auto item_id = guid::literal("ff0589f8-a148-45d8-be0f-5e69454716ac");
struct item {
  explicit item(int n) : n(n) {}
  item(item&&) noexcept = default;
  item& operator=(item&&) noexcept = default;
  int n;
};
int calls = 0;
result<item> make_item(int n) {
  ++calls;
  if (n < 0)
    return caors::unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  return item{n};
}
caors::value row(int n) {
  return caors::value::record(item_id, std::array{caors::record_field{"n", caors::value{n}}})
      .value();
}
caors::value table(std::initializer_list<caors::map_entry> entries) {
  return caors::value::map({entries.begin(), entries.size()}).value();
}
caors::value members(std::initializer_list<caors::value> elements) {
  return caors::value::set({elements.begin(), elements.size()}).value();
}
struct by_group {
  int width = 1;
  bool operator()(int a, int b) const { return a / width < b / width; }
};

TEST_CASE("映射预检使用目标比较器，键冲突不构造映射值", "[serialization]") {
  using container = std::pmr::map<int, item, by_group>;
  meta::registry_builder types;
  REQUIRE(types.type<item>(caors::stable_type_id{item_id})
              .metadata(record{record_policy::all})
              .property<&item::n>("n")
              .factory<&make_item>(factory_binding{"n"})
              .commit()
              .ok());
  auto registry = types.build().value();
  auto native = registry.resolve<container>();
  plan_set_builder builder{registry};
  REQUIRE(builder
              .add_root(native, plan_operation::capture | plan_operation::construct |
                                    plan_operation::restore_into | plan_operation::replace)
              .ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  caors::tracking_resource arena, scratch, output;
  container target(by_group{10}, &arena);
  target.try_emplace(40, 4);
  auto ref = meta::make_any_ref(native, target);
  execution_options options{.scratch_resource = &scratch, .result_resource = &output};
  calls = 0;
  auto bad = root.restore_into(ref, table({{caors::value{1}, row(1)}, {caors::value{9}, row(2)}}),
                               options);
  REQUIRE_FALSE(bad);
  REQUIRE(bad.error().path.size() == 2);
  CHECK(bad.error().path[0] == "1");
  CHECK(bad.error().path[1] == "key");
  CHECK(calls == 0);
  CHECK(target.at(40).n == 4);
  auto rejected = root.restore_into(
      ref, table({{caors::value{11}, row(1)}, {caors::value{25}, row(-1)}}), options);
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error().path.back() == "value");
  CHECK(target.at(40).n == 4);
  const auto expected = table({{caors::value{25}, row(8)}, {caors::value{11}, row(7)}});
  REQUIRE(root.restore_into(ref, expected, options));
  CHECK(target.get_allocator().resource() == &arena);
  CHECK(target.key_comp().width == 10);
  CHECK_FALSE(target.contains(40));
  CHECK(target.at(19).n == 7);
  CHECK(root.capture(ref).value() == expected);
  auto owned = root.construct(expected, options);
  REQUIRE(owned);
  CHECK(owned->try_cast<const container>()->get_allocator().resource() == &output);
  CHECK(scratch.statistics().bytes_in_use == 0);
}

TEST_CASE("运行期比较器可采集和恢复，构造资格单独检查", "[serialization]") {
  auto order = [offset = 10](int a, int b) { return a / offset < b / offset; };
  using container = std::set<int, decltype(order)>;
  static_assert(!meta::detail::meta_default_constructible<container>());
  auto registry = meta::registry_builder{}.build().value();
  auto native = registry.resolve<container>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::capture | plan_operation::restore_into).ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  container dest(order);
  auto ref = meta::make_any_ref(native, dest);
  REQUIRE(root.restore_into(ref, members({caors::value{12}, caors::value{21}})));
  CHECK(dest.contains(18));
  CHECK_FALSE(root.restore_into(ref, members({caors::value{11}, caors::value{18}})));
  CHECK(dest.size() == 2);
  plan_set_builder construction{registry};
  REQUIRE(construction.add_root(native, plan_operation::construct).ok());
  CHECK_FALSE(construction.build());
}

TEST_CASE("哈希映射与集合分别保存规范键序，集合每个元素只占一个节点", "[serialization]") {
  using map = std::unordered_map<int, int>;
  using hash_set = std::unordered_set<int>;
  auto registry = meta::registry_builder{}.build().value();
  plan_set_builder builder{registry};
  const auto operations =
      plan_operation::capture | plan_operation::restore_into | plan_operation::construct;
  REQUIRE(builder.add_root<map>(operations).ok());
  REQUIRE(builder.add_root<hash_set>(operations).ok());
  REQUIRE(builder.add_root<std::set<unsigned>>(operations).ok());
  auto plans = builder.build().value();
  auto map_type = registry.resolve<map>();
  auto map_plan = plans.find(map_type).value();
  map unordered{{7, 1}, {2, 9}};
  unordered.max_load_factor(0.4F);
  auto map_ref = meta::make_any_ref(map_type, unordered);
  auto saved = map_plan.capture(map_ref).value();
  CHECK(saved.as_map()->entries.front().key == caors::value{2});
  REQUIRE(map_plan.restore_into(map_ref, table({{caors::value{8}, caors::value{6}}})));
  REQUIRE(unordered.size() == 1);
  CHECK(unordered.at(8) == 6);
  CHECK(unordered.max_load_factor() == 0.4F);

  auto set_type = registry.resolve<hash_set>();
  auto set_plan = plans.find(set_type).value();
  hash_set set{9};
  auto ref = meta::make_any_ref(set_type, set);
  auto input = members({caors::value{8}, caors::value{2}});
  CHECK_FALSE(set_plan.restore_into(ref, input, {.max_nodes = 2}));
  REQUIRE(set_plan.restore_into(ref, input, {.max_nodes = 3}));
  CHECK(set_plan.capture(ref, {.max_nodes = 3}).value() == input);
  CHECK_FALSE(set_plan.capture(ref, {.max_nodes = 2}));
  auto schema = set_plan.export_schema().value();
  REQUIRE(std::holds_alternative<schema_set>(schema.nodes()[schema.root()]));
  value_writer output;
  REQUIRE(set_plan.write(output.events(), ref.as_const()));
  CHECK(output.finish().value() == input);
  CHECK(json::encode(set_plan, set).value() == "[2,8]");
  CHECK_FALSE(json::restore_into(set_plan, set, R"({"2":null})"));
  CHECK_FALSE(json::restore_into(set_plan, set, "[[2,null]]"));
  CHECK_FALSE(json::restore_into(set_plan, set, "[1,1]"));
  CHECK_FALSE(set_plan.restore_into(ref, table({{caors::value{2}, {}}})));
  CHECK(set_plan.capture(ref).value() == input);
  const auto binary = messagepack::encode(set_plan, set).value();
  REQUIRE(binary.view().front() == std::byte{0x92});
  set.clear();
  REQUIRE(messagepack::restore_into(set_plan, set, binary));
  CHECK(set_plan.capture(ref).value() == input);
  CHECK_FALSE(set_plan.restore_into(ref, table({{caors::value{5}, caors::value{0}}})));
  CHECK_FALSE(set_plan.restore_into(ref, members({caors::value{5U}})));
  CHECK(set.contains(8));
  auto sorted = plans.find(registry.resolve<std::set<unsigned>>()).value();
  REQUIRE(sorted.construct(members({caors::value{9U}})));
  plan_set_builder unsupported{registry};
  REQUIRE(unsupported.add_root<std::set<double>>().ok());
  CHECK_FALSE(unsupported.build());
}
TEST_CASE("集合计划使用整份注册绑定，写入操作缺失时拒绝构建恢复计划",
          "[serialization][capability]") {
  namespace cap = caors::meta::cap;
  using native = std::set<int>;
  auto binding = cap::model<cap::set, cap::set_traits<native>>::make();
  binding.ops.visit = [](const void* host, void* ctx, cap::detail::keyed_visitor visitor) {
    const auto& keys = *static_cast<const native*>(host);
    return keys.empty() || visitor(ctx, &*keys.rbegin(), nullptr);
  };
  binding.ops.size = [](const void* host) -> std::size_t {
    return !static_cast<const native*>(host)->empty();
  };
  binding.ops.insert = nullptr;
  meta::registry_builder builder;
  constexpr auto id = guid::literal("87696e28-1d58-4031-9589-8b8cbb470abf");
  REQUIRE(
      builder.type<native>(caors::stable_type_id{id}).capability<cap::set>(binding).commit().ok());
  auto registry = builder.build().value();
  auto type = registry.resolve<native>();
  plan_set_builder capture{registry};
  REQUIRE(capture.add_root(type, plan_operation::capture).ok());
  auto plans = capture.build().value();
  native values{1, 3};
  auto host = meta::make_any_ref(type, values);
  auto view = host.capability<cap::set>().value();
  CHECK_FALSE(view.iterable());
  CHECK(view.begin() == view.end());
  CHECK(plans.find(type).value().capture(host).value() == members({caors::value{3}}));
  plan_set_builder restore{registry};
  REQUIRE(restore.add_root(type, plan_operation::restore_into).ok());
  CHECK_FALSE(restore.build());
}

} // namespace

TEST_CASE("原生集合与映射的布尔键在编译存档计划时被拒绝", "[serialization]") {
  using namespace caors;
  meta::registry_builder builder;
  const auto registry = builder.build().value();
  for (auto type : {registry.resolve<std::set<bool>>(), registry.resolve<std::map<bool, int>>()}) {
    serialization::plan_set_builder plans{registry};
    REQUIRE(plans.add_root(type).ok());
    auto compiled = plans.build();
    REQUIRE_FALSE(compiled);
    CHECK(compiled.error().cause == serialization::errc::unsupported);
  }
}

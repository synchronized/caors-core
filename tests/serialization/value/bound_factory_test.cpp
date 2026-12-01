// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include <stdexcept>

#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
using namespace caors::serialization;

constexpr guid key_id = guid::literal("9cc915a1-762f-4e96-bb78-af2621d904c4");
struct key {
  explicit key(int input) : value(input) {}
  key(const key&) = delete;
  key(key&&) = delete;
  const int value;
};
key make_key(int input) noexcept { return key{input + 1}; }

struct quantity {
  quantity() : value(42) {}
  quantity(int a, int b) : value(a + b) {}
  explicit quantity(int input) : value(input) {}
  int value;
};
result<quantity> make_quantity(int input) {
  if (input < 0)
    return caors::unexpected{error{std::make_error_code(std::errc::result_out_of_range)}};
  return quantity{input};
}

struct quantity_slot {
  quantity stored{10};
  mutable int reads = 0;
  int writes = 0;
  const quantity& get() const {
    ++reads;
    return stored;
  }
  bool install(quantity&& value) {
    ++writes;
    if (value.value == 13)
      return false;
    stored = std::move(value);
    return true;
  }
};

core::value data(int x) {
  const core::record_field field{"v", core::value{x}};
  return core::value::record(key_id, {&field, 1}).value();
}

TEST_CASE("工厂可直接在最终地址生成不可移动对象", "[serialization]") {
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<key>(key_id)
                    .metadata(record{record_policy::all})
                    .property<&key::value>("v")
                    .factory<&make_key>(factory_binding{"v"})
                    .commit());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<key>(plan_operation::construct));
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  auto candidate = root.construct(data(7));
  REQUIRE(candidate);
  CHECK(candidate->try_get<key>()->value == 8);
}

TEST_CASE("失败工厂保留错误分类，成功工厂只消费一次参数", "[serialization]") {
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<quantity>(key_id)
                    .metadata(record{record_policy::all})
                    .property<&quantity::value>("v")
                    .factory<&make_quantity>(factory_binding{"v"})
                    .commit());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(
      builder.add_root<quantity>(plan_operation::construct | plan_operation::restore_into));
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<quantity>()).value();
  auto bad = root.construct(data(-2));
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == error{std::make_error_code(std::errc::result_out_of_range)});
  auto good = root.construct(data(9));
  REQUIRE(good);
  CHECK(good->try_get<quantity>()->value == 9);
  REQUIRE(root.restore_into(good->ref(), data(-3)));
  CHECK(good->try_get<quantity>()->value == -3);
}

TEST_CASE("整值替换先构造候选，再向当前位置写入一次", "[serialization]") {
  constexpr auto slot_id = guid::literal("9cc915a1-762f-4e96-bb78-af2621d904c5");
  static int calls;
  calls = 0;
  constexpr auto factory = +[](int input) -> result<quantity> {
    ++calls;
    return make_quantity(input);
  };
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<quantity>(key_id)
                    .metadata(record{record_policy::all})
                    .property<&quantity::value>("v")
                    .factory<factory>(factory_binding{"v"})
                    .commit());
  REQUIRE_FALSE(types.type<quantity_slot>(slot_id)
                    .property<&quantity_slot::get, &quantity_slot::install>("stored")
                    .commit());
  auto registry = types.build().value();
  const auto native = registry.resolve<quantity>();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root(native, plan_operation::replace));
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  quantity_slot slot;
  auto owner = registry.resolve<quantity_slot>();
  auto binding = meta::property_binding::bind(registry, owner, string_name{"stored"}).value();
  auto target = meta::value_ref::property(binding, meta::any_ref::from(owner, &slot));
  CHECK_FALSE(root.construct(data(2)));
  REQUIRE_FALSE(root.replace(target, data(-1)));
  CHECK(calls == 1);
  CHECK(slot.writes == 0);
  REQUIRE_FALSE(root.replace(target, data(13)));
  CHECK(slot.writes == 1);
  CHECK(slot.stored.value == 10);
  REQUIRE(root.replace(target, data(9)));
  CHECK(slot.stored.value == 9);
  CHECK(slot.writes == 2);
  CHECK(slot.reads == 0);
  auto fail_edit = target.modify_copy([](const meta::any_ref& candidate) -> result<void> {
    candidate.try_get_mutable<quantity>()->value = 31;
    return caors::unexpected{error{std::make_error_code(std::errc::invalid_argument)}};
  });
  CHECK_FALSE(fail_edit);
  CHECK(slot.writes == 2);
  CHECK(slot.reads == 1);
  CHECK(slot.stored.value == 9);

  auto direct = meta::value_ref::direct(meta::any_ref::from(native, &slot.stored));
  REQUIRE(root.replace(direct, data(12)));
  CHECK(slot.stored.value == 12);
  auto readonly =
      meta::value_ref::property(binding, meta::any_ref::from(owner, &std::as_const(slot)));
  const auto before = calls;
  auto wrong = meta::value_ref::direct(meta::any_ref::from(slot.stored));
  CHECK_FALSE(root.replace(wrong, data(3)));
  CHECK_FALSE(root.replace(readonly, data(3)));
  CHECK(calls == before);
  auto view = std::move(direct).as_const();
  CHECK_FALSE(direct.valid());
  CHECK(view.readable());
  CHECK_FALSE(view.try_borrow_const().mutable_data());
}

TEST_CASE("直接位置成功后消费候选，保留目标资源并拒绝消费宿主", "[meta]") {
  using items = std::pmr::vector<int>;
  auto registry = meta::registry_builder{}.build().value();
  auto native = registry.resolve<items>();
  memory::tracking_resource resource;
  items original{&resource};
  auto location = meta::value_ref::direct(meta::any_ref::from(native, &original));
  auto candidate = meta::any::default_construct(native);
  candidate.try_get_mutable<items>()->push_back(8);
  REQUIRE(location.set(std::move(candidate)));
  CHECK_FALSE(candidate);
  REQUIRE(original.size() == 1);
  CHECK(original.front() == 8);
  CHECK(original.get_allocator().resource() == &resource);

  auto pointer = registry.resolve<std::unique_ptr<int>>();
  auto owned = meta::any::default_construct(pointer);
  *owned.try_get_mutable<std::unique_ptr<int>>() = std::make_unique<int>(17);
  CHECK_FALSE(location.set(std::move(owned)));
  REQUIRE(owned);
  auto self = meta::value_ref::direct(owned.ref());
  CHECK_FALSE(self.set(std::move(owned)));
  REQUIRE(owned);
  std::unique_ptr<int> destination;
  auto direct = meta::value_ref::direct(meta::any_ref::from(pointer, &destination));
  REQUIRE(direct.set(std::move(owned)));
  REQUIRE(destination);
  CHECK(*destination == 17);
  CHECK_FALSE(owned);
}

TEST_CASE("构造签名与选中字段在计划发布前完整校验", "[serialization]") {
  meta::registry_builder types;
  auto entry = types.type<quantity>(key_id);
  entry.metadata(record{record_policy::all}).property<&quantity::value>("v");
  SECTION("同一类型同时选择构造和工厂") {
    entry.constructor<int>(constructor_binding{"v"}).factory<&make_quantity>(factory_binding{"v"});
  }
  SECTION("缺少参数绑定") { entry.constructor<int>(constructor_binding{}); }
  SECTION("未登记的逻辑名") { entry.constructor<int>(constructor_binding{"absent"}); }
  SECTION("原生参数类型不匹配") { entry.constructor<short>(constructor_binding{"v"}); }
  SECTION("同一字段只消费一次") { entry.constructor<int, int>(constructor_binding{"v", "v"}); }
  REQUIRE_FALSE(entry.commit());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<quantity>(plan_operation::construct));
  CHECK_FALSE(builder.build());
}
key make_default_key() { return key{91}; }
TEST_CASE("零参数工厂在没有逻辑字段时仍可生成对象", "[serialization]") {
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<key>(key_id)
                    .metadata(record{})
                    .factory<&make_default_key>(factory_binding{})
                    .commit());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<key>(plan_operation::construct));
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  auto value = root.construct(core::value::record(key_id, {}).value());
  REQUIRE(value);
  CHECK(value->try_get<key>()->value == 91);
}

#if CAORS_HAS_EXCEPTIONS
key fail_key(int) { throw std::domain_error{"factory"}; }

TEST_CASE("工厂抛异常后释放临时参数与最终对象分配", "[serialization]") {
  meta::registry_builder types;
  REQUIRE_FALSE(types.type<key>(key_id)
                    .metadata(record{record_policy::all})
                    .property<&key::value>("v")
                    .factory<&fail_key>(factory_binding{"v"})
                    .commit());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE_FALSE(builder.add_root<key>(plan_operation::construct));
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  memory::tracking_resource scratch;
  memory::tracking_resource output;
  execution_options options{.scratch_resource = &scratch, .result_resource = &output};
  CHECK_THROWS_AS((void)root.construct(data(1), options), std::domain_error);
  CHECK(output.statistics().allocation_count > 0);
  CHECK(output.statistics().bytes_in_use == 0);
  CHECK(scratch.statistics().bytes_in_use == 0);
}
#endif
} // namespace

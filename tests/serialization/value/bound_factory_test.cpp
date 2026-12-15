// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/meta/registry_builder.h"
#include "caors/serialization/plan_set.h"
#include <array>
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

int factory_calls;
result<quantity> make_counted_quantity(int input) {
  ++factory_calls;
  return make_quantity(input);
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

caors::value data(int x) {
  const caors::record_field field{"v", caors::value{x}};
  return caors::value::record(key_id, {&field, 1}).value();
}

TEST_CASE("工厂可直接在最终地址生成不可移动对象", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<key>(caors::stable_type_id{key_id})
              .metadata(record{record_policy::all})
              .property<&key::value>("v")
              .factory<&make_key>()(factory_binding{"v"})
              .commit()
              .ok());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<key>(plan_operation::construct).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  auto candidate = root.construct(data(7));
  REQUIRE(candidate);
  CHECK(candidate->try_cast<const key>()->value == 8);

  int input = 7;
  const auto type = registry.resolve<key>();
  std::array foreign{meta::arg(input)};
  CHECK(type.constructions().match(meta::construction_source::factory, foreign).kind() ==
        meta::match_kind::none);
  std::array local{meta::arg(meta::make_any_ref(registry.resolve<int>(), input))};
  const auto factory = type.constructions().match(meta::construction_source::factory, local);
  REQUIRE(factory);
  CHECK_FALSE(factory.value().invoke(type, foreign));
  auto owned = factory.value().invoke(type, local).value();
  REQUIRE(owned.try_cast<const key>());
  CHECK(owned.try_cast<const key>()->value == 8);
}

TEST_CASE("失败工厂保留错误分类，成功工厂只消费一次参数", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<quantity>(caors::stable_type_id{key_id})
              .metadata(record{record_policy::all})
              .property<&quantity::value>("v")
              .factory<&make_quantity>()(factory_binding{"v"})
              .commit()
              .ok());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(
      builder.add_root<quantity>(plan_operation::construct | plan_operation::restore_into).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<quantity>()).value();
  auto bad = root.construct(data(-2));
  REQUIRE_FALSE(bad);
  CHECK(bad.error().cause == error{std::make_error_code(std::errc::result_out_of_range)});
  auto good = root.construct(data(9));
  REQUIRE(good);
  CHECK(good->try_cast<const quantity>()->value == 9);
  REQUIRE(root.restore_into(good->borrow(), data(-3)));
  CHECK(good->try_cast<const quantity>()->value == -3);
}

TEST_CASE("构造和工厂的注解按签名隔离，只有带绑定的签名进入计划", "[serialization][meta]") {
  struct label {
    int value;
  };
  meta::registry_builder builder;
  auto candidate = builder.type<quantity>(caors::stable_type_id{key_id});
  auto zero = candidate.metadata(record{record_policy::all})
                  .property<&quantity::value>("v")
                  .constructor<>();
  auto factory = zero.factory<&make_quantity>();
  auto one = factory.constructor<int>();
  factory(label{3});
  zero(label{1});
  REQUIRE(one(label{2}, constructor_binding{"v"}).commit().ok());
  const auto registry = builder.build().value();
  const auto type = registry.resolve<quantity>();
  const auto signatures = type.constructions();
  REQUIRE(signatures.size() == 3);
  static_assert(std::is_trivially_copyable_v<meta::construction>);
  static_assert(sizeof(meta::construction) == sizeof(void*));
  static_assert(std::is_same_v<decltype(signatures[0]), meta::construction>);
  const auto copied = signatures.front();
  CHECK(&copied.metadata() == &signatures.front().metadata());
  CHECK(copied.owner() == type.id());
  REQUIRE(signatures[0].metadata().find<label>());
  REQUIRE(signatures[1].metadata().find<label>());
  REQUIRE(signatures[2].metadata().find<label>());
  CHECK(signatures[0].metadata().find<label>()->value == 1);
  CHECK(signatures[1].metadata().find<label>()->value == 3);
  CHECK(signatures[2].metadata().find<label>()->value == 2);
  CHECK(signatures[1].source() == meta::construction_source::factory);
  CHECK_FALSE(type.metadata().find<constructor_binding>());
  plan_set_builder plans{registry};
  REQUIRE(plans.add_root(type, plan_operation::construct).ok());
  const auto compiled_plans = plans.build().value();
  const auto root = compiled_plans.find(type).value();
  const auto restored = root.construct(data(-2));
  REQUIRE(restored);
  REQUIRE(restored->try_cast<const quantity>());
  CHECK(restored->try_cast<const quantity>()->value == -2);

  meta::registry_builder next;
  REQUIRE(next.type<quantity>(caors::stable_type_id{key_id}).constructor<>().commit().ok());
  const auto other = next.build().value();
  CHECK_FALSE(copied.invoke(other, other.resolve<quantity>(), {}, nullptr));
  CHECK_FALSE(copied.invoke(other.resolve<quantity>()));

  int negative = -2;
  std::array args{meta::arg(meta::make_any_ref(registry.resolve<int>(), negative))};
  const auto checked_factory = type.constructions().match(meta::construction_source::factory, args);
  REQUIRE(checked_factory);
  CHECK(&checked_factory.value().metadata() == &signatures[1].metadata());
  const auto factory_copy = checked_factory.value();
  auto rejected = factory_copy.invoke(type, args);
  REQUIRE_FALSE(rejected);
  CHECK(rejected.error() == error{std::make_error_code(std::errc::result_out_of_range)});
  REQUIRE(copied.invoke(type));
  auto made = copied.invoke(registry, type, {}, nullptr);
  REQUIRE(made);
  REQUIRE(made->try_cast<const quantity>());
  CHECK(made->try_cast<const quantity>()->value == 42);
}

TEST_CASE("重复构造声明和同一签名上的重复注解拒绝整份候选", "[meta]") {
  meta::registry_builder builder;
  auto candidate = builder.type<quantity>(caors::stable_type_id{key_id});
  SECTION("同一构造签名") { candidate.constructor<int>().constructor<int>(); }
  SECTION("同一工厂") { candidate.factory<&make_quantity>().factory<&make_quantity>(); }
  SECTION("同一签名上的同类型注解") {
    auto constructor = candidate.constructor<int>();
    constructor(constructor_binding{"v"});
    constructor(constructor_binding{"v"});
  }
  CHECK(candidate.commit() == meta::registration_errc::duplicate_component);
  const auto published = builder.build();
  REQUIRE(published);
  CHECK_FALSE(published->resolve(caors::type_id_of<quantity>()));
}

TEST_CASE("整值替换先构造候选，再向当前位置写入一次", "[serialization]") {
  constexpr auto slot_id = guid::literal("9cc915a1-762f-4e96-bb78-af2621d904c5");
  factory_calls = 0;
  meta::registry_builder types;
  REQUIRE(types.type<quantity>(caors::stable_type_id{key_id})
              .metadata(record{record_policy::all})
              .property<&quantity::value>("v")
              .factory<&make_counted_quantity>()(factory_binding{"v"})
              .commit()
              .ok());
  REQUIRE(types.type<quantity_slot>(caors::stable_type_id{slot_id})
              .property<&quantity_slot::get, &quantity_slot::install>("stored")
              .commit()
              .ok());
  auto registry = types.build().value();
  const auto native = registry.resolve<quantity>();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root(native, plan_operation::replace).ok());
  auto plans = builder.build().value();
  auto root = plans.find(native).value();
  quantity_slot slot;
  auto owner = registry.resolve<quantity_slot>();
  const auto field = owner.find_property("stored");
  auto target = field.bind(meta::make_any_ref(owner, slot));
  CHECK_FALSE(root.construct(data(2)));
  REQUIRE_FALSE(root.replace(target, data(-1)));
  CHECK(factory_calls == 1);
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

  auto direct = meta::value_ref::direct(meta::make_any_ref(native, slot.stored));
  REQUIRE(root.replace(direct, data(12)));
  CHECK(slot.stored.value == 12);
  auto readonly = field.bind(meta::make_any_ref(owner, std::as_const(slot)));
  const auto before = factory_calls;
  auto wrong = meta::value_ref::direct(meta::make_any_ref(slot.stored));
  CHECK_FALSE(root.replace(wrong, data(3)));
  static_assert(std::same_as<decltype(readonly), meta::const_value_ref>);
  CHECK_FALSE(readonly.writable());
  CHECK(factory_calls == before);
  auto view = std::move(direct).as_const();
  CHECK_FALSE(direct.valid());
  CHECK(view.readable());
  CHECK_FALSE(view.try_borrow_const().writable());
}

TEST_CASE("直接位置成功后消费候选，保留目标资源并拒绝消费宿主", "[meta]") {
  using items = std::pmr::vector<int>;
  auto registry = meta::registry_builder{}.build().value();
  auto native = registry.resolve<items>();
  caors::tracking_resource resource;
  items original{&resource};
  auto location = meta::value_ref::direct(meta::make_any_ref(native, original));
  auto candidate = meta::make_any(native);
  candidate.try_cast<items>()->push_back(8);
  REQUIRE(location.set(std::move(candidate)));
  CHECK_FALSE(candidate);
  REQUIRE(original.size() == 1);
  CHECK(original.front() == 8);
  CHECK(original.get_allocator().resource() == &resource);

  auto pointer = registry.resolve<std::unique_ptr<int>>();
  auto owned = meta::make_any(pointer);
  *owned.try_cast<std::unique_ptr<int>>() = std::make_unique<int>(17);
  CHECK_FALSE(location.set(std::move(owned)));
  REQUIRE(owned);
  auto self = meta::value_ref::direct(owned.borrow());
  CHECK_FALSE(self.set(std::move(owned)));
  REQUIRE(owned);
  std::unique_ptr<int> destination;
  auto direct = meta::value_ref::direct(meta::make_any_ref(pointer, destination));
  REQUIRE(direct.set(std::move(owned)));
  REQUIRE(destination);
  CHECK(*destination == 17);
  CHECK_FALSE(owned);
}

TEST_CASE("构造签名与选中字段在计划发布前完整校验", "[serialization]") {
  meta::registry_builder types;
  auto entry = types.type<quantity>(caors::stable_type_id{key_id});
  entry.metadata(record{record_policy::all}).property<&quantity::value>("v");
  SECTION("同一类型同时选择构造和工厂") {
    entry.constructor<int>(constructor_binding{"v"})
        .factory<&make_quantity>()(factory_binding{"v"});
  }
  SECTION("两个构造签名都标记为持久化入口") {
    entry.constructor<int>()(constructor_binding{"v"}).constructor<>()(constructor_binding{});
  }
  SECTION("工厂上的构造绑定") { entry.factory<&make_quantity>()(constructor_binding{"v"}); }
  SECTION("构造签名上的工厂绑定") { entry.constructor<int>()(factory_binding{"v"}); }
  SECTION("缺少参数绑定") { entry.constructor<int>(constructor_binding{}); }
  SECTION("未登记的逻辑名") { entry.constructor<int>(constructor_binding{"absent"}); }
  SECTION("原生参数类型不匹配") { entry.constructor<short>(constructor_binding{"v"}); }
  SECTION("同一字段只消费一次") { entry.constructor<int, int>(constructor_binding{"v", "v"}); }
  REQUIRE(entry.commit().ok());
  const auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<quantity>(plan_operation::construct).ok());
  CHECK_FALSE(builder.build());
}
key make_default_key() { return key{91}; }
TEST_CASE("零参数工厂在没有逻辑字段时仍可生成对象", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<key>(caors::stable_type_id{key_id})
              .metadata(record{})
              .factory<&make_default_key>()(factory_binding{})
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<key>(plan_operation::construct).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  auto value = root.construct(caors::value::record(key_id, {}).value());
  REQUIRE(value);
  CHECK(value->try_cast<const key>()->value == 91);
}

#if CAORS_HAS_EXCEPTIONS
key make_nonnegative_key(int input) {
  if (input < 0)
    throw std::domain_error{"factory"};
  return key{input};
}

TEST_CASE("工厂抛异常后释放临时参数与最终对象分配", "[serialization]") {
  meta::registry_builder types;
  REQUIRE(types.type<key>(caors::stable_type_id{key_id})
              .metadata(record{record_policy::all})
              .property<&key::value>("v")
              .factory<&make_nonnegative_key>()(factory_binding{"v"})
              .commit()
              .ok());
  auto registry = types.build().value();
  plan_set_builder builder{registry};
  REQUIRE(builder.add_root<key>(plan_operation::construct).ok());
  const auto plans = builder.build().value();
  const auto root = plans.find(registry.resolve<key>()).value();
  caors::tracking_resource scratch;
  caors::tracking_resource output;
  execution_options options{.scratch_resource = &scratch, .result_resource = &output};
  CHECK_THROWS_AS((void)root.construct(data(-1), options), std::domain_error);
  CHECK(output.statistics().allocation_count > 0);
  CHECK(output.statistics().bytes_in_use == 0);
  CHECK(scratch.statistics().bytes_in_use == 0);
  auto retry = root.construct(data(1), options);
  REQUIRE(retry);
  CHECK(retry->try_cast<const key>()->value == 1);
}
#endif
} // namespace

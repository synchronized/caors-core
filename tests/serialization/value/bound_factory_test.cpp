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

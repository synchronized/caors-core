// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_ref.h"

#include <catch2/catch_all.hpp>
#include <span>
#include <vector>

namespace {
using namespace caors;

TEST_CASE("只读位置可拥有仅提供读取操作的自定义模型", "[meta]") {
  struct readonly {
    meta::any_ref item;
    meta::location_access access() const { return {true, true, true}; }
    meta::any_ref borrow_const() const { return item; }
    result<meta::any> read(memory_resource* r) const {
      return meta::any::copy_from_raw(item.get_type(), item.data(), r);
    }
  };
  auto registry = meta::registry_builder{}.build().value();
  const auto type = registry.resolve<int>();
  int number = 17;
  auto view = meta::const_value_ref::locate(type, readonly{meta::any_ref::from(type, &number)});
  REQUIRE(view.try_borrow_const());
  CHECK_FALSE(view.try_borrow_const().mutable_data());
  auto result = view.read();
  REQUIRE(result);
  CHECK(*result->try_get<int>() == 17);
}

TEST_CASE("序列位置跨扩容和元素重排按下标重新定位", "[meta]") {
  auto registry = meta::registry_builder{}.build().value();
  std::vector<int> items{7, 8};
  auto host = meta::any_ref::from(registry.resolve<std::vector<int>>(), &items);
  auto slot = meta::value_ref::sequence_element(host, 1);
  REQUIRE(slot.valid());
  REQUIRE(slot.get_type().same_context_type(registry.resolve<int>()));
  auto candidate = meta::any::default_construct(registry.resolve<int>());
  *candidate.try_get_mutable<int>() = 42;
  items.reserve(items.capacity() + 20);
  items.insert(items.begin(), 55);
  REQUIRE(slot.set(std::move(candidate)));
  CHECK(items[1] == 42);
  CHECK(items[2] == 8);
  items.clear();
  CHECK(slot.valid());
  CHECK_FALSE(slot.available());
  CHECK_FALSE(slot.read());
  CHECK_FALSE(slot.try_borrow());
  items = {1, 2};
  REQUIRE(slot.available());
  REQUIRE(slot.try_borrow());
  CHECK(*slot.try_borrow().try_get<int>() == 2);
}

TEST_CASE("可写 span 对象的只读元素保持可读并拒绝写入", "[meta]") {
  auto registry = meta::registry_builder{}.build().value();
  const int value = 9;
  std::span<const int> view{&value, 1};
  auto host = meta::any_ref::from(registry.resolve<decltype(view)>(), &view);
  auto slot = meta::value_ref::sequence_element(host, 0);
  REQUIRE(slot.available());
  REQUIRE(slot.const_borrowable());
  REQUIRE(slot.readable());
  CHECK_FALSE(slot.writable());
  CHECK_FALSE(slot.borrowable());
  auto copy = slot.read();
  REQUIRE(copy);
  CHECK(*copy->try_get<int>() == 9);
}
} // namespace

TEST_CASE("可空值位置在元素重建后重新定位，写入不创建元素", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  std::optional<int> host;
  auto ref = caors::meta::any_ref::from(host);
  auto view = ref.capability<cap::optional, cap::access::read_write>();
  REQUIRE(view);
  auto location = view->value();
  REQUIRE(location.valid());
  CHECK_FALSE(location.available());
  auto candidate = caors::meta::any::from(24);
  CHECK_FALSE(location.set(std::move(candidate)));
  REQUIRE(candidate);
  CHECK_FALSE(host);
  REQUIRE(view->emplace(std::move(candidate)));
  CHECK_FALSE(candidate);
  REQUIRE(location.try_borrow().try_set(31));
  CHECK(host.value() == 31);
  auto readonly = view->as_const().value();
  CHECK_FALSE(readonly.try_borrow_const().writable());
  REQUIRE(view->reset());
  CHECK_FALSE(readonly.available());
  auto wrong = caors::meta::any::from(true);
  CHECK_FALSE(view->emplace(std::move(wrong)));
  CHECK(wrong);
  host.emplace(49);
  CHECK(location.try_borrow_const().data() == std::addressof(*host));
}

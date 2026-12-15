// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/cap/sequence/model.h"
#include "caors/meta/cap/sequence/std.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_path.h"

#include "caors/meta/value/value_ref.h"
#include <type_traits>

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
    result<meta::any> read(caors::memory_resource* r) const {
      return meta::any::copy_from_raw(item.get_type(), item.data(), r);
    }
  };
  auto registry = meta::registry_builder{}.build().value();
  const auto type = registry.resolve<int>();
  int number = 17;
  auto view = meta::const_value_ref::locate(type, readonly{meta::make_any_ref(type, number)});
  REQUIRE(view.try_borrow_const());
  CHECK_FALSE(view.try_borrow_const().writable());
  auto result = view.read();
  REQUIRE(result);
  CHECK(*result->try_cast<const int>() == 17);
}

TEST_CASE("序列位置跨扩容和元素重排按下标重新定位", "[meta]") {
  auto registry = meta::registry_builder{}.build().value();
  std::vector<int> items{7, 8};
  auto host = meta::make_any_ref(registry.resolve<std::vector<int>>(), items);
  auto sequence = host.capability<meta::cap::sequence, meta::cap::access::read_write>();
  REQUIRE(sequence);
  auto slot = sequence->at(1);
  REQUIRE(slot.valid());
  REQUIRE(slot.get_type().same_context_type(registry.resolve<int>()));
  auto candidate = meta::make_any(registry.resolve<int>());
  *candidate.try_cast<int>() = 42;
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

TEST_CASE("位向量按索引读写，扩容后重新定位且不暴露元素地址", "[meta][path]") {
  using namespace meta;
  auto registry = registry_builder{}.build().value();
  std::vector<bool> bits{true, false};
  auto host = meta::make_any_ref(registry.resolve<decltype(bits)>(), bits);
  auto view = host.capability<cap::sequence, cap::access::read_write>().value();
  auto slot = view.at(1);
  REQUIRE(slot.available());
  REQUIRE(slot.writable());
  CHECK_FALSE(slot.try_borrow());
  CHECK_FALSE(slot.try_borrow_const());
  auto before = slot.read();
  REQUIRE(before);
  CHECK_FALSE(*before->try_cast<const bool>());
  bits.reserve(bits.capacity() + 128);
  bits.insert(bits.begin(), false);
  auto changed = slot.read().value();
  CHECK(*changed.try_cast<const bool>());
  CHECK_FALSE(*before->try_cast<const bool>());
  static_assert(!std::is_same_v<caors::value_path, meta::value_path>);
  meta::value_path path{index_step{1}};
  REQUIRE(modify_path(registry, host, path, [](any_ref value) -> result<void> {
    *value.try_get_mutable<bool>() = false;
    return {};
  }));
  CHECK_FALSE(bits[1]);
  bool bit = true;
  REQUIRE(set_path(registry, host, path, meta::make_any_ref(registry.resolve<bool>(), bit)));
  auto ro = view.as_const().at(1);
  CHECK_FALSE(ro.writable());
  CHECK_FALSE(ro.try_borrow_const());
  auto from_path = read_path(registry, host, path).value();
  REQUIRE(*from_path.try_cast<const bool>());
  auto source = any::copy_from_raw(registry.resolve<bool>(), &bit);
  bits.clear();
  CHECK_FALSE(slot.available());
  CHECK_FALSE(slot.read());
  CHECK_FALSE(slot.set(std::move(source)));
  REQUIRE(source);
  bits.resize(2);
  REQUIRE(slot.set(std::move(source)));
  CHECK_FALSE(source);
  CHECK(bits[1]);
}

TEST_CASE("本代只读代理绑定保留读取能力并拒绝写回", "[meta][capability]") {
  namespace cap = meta::cap;
  using bits = std::vector<bool>;
  auto binding = cap::model<cap::sequence, cap::sequence_traits<bits>>::make();
  binding.ops.write_proxy = nullptr;
  meta::registry_builder builder;
  REQUIRE(builder.type<bits>(caors::stable_type_id::literal("024b4651-2244-4934-85eb-f0f3639447ff"))
              .capability<cap::sequence>(binding)
              .commit()
              .ok());
  auto registry = builder.build().value();
  bits values{false};
  auto host = meta::make_any_ref(registry.resolve<bits>(), values);
  auto sequence = host.capability<meta::cap::sequence, meta::cap::access::read_write>();
  REQUIRE(sequence);
  auto slot = sequence->at(0);
  REQUIRE(slot.readable());
  CHECK_FALSE(slot.writable());
  auto cleared = slot.read().value();
  CHECK_FALSE(*cleared.try_cast<const bool>());
  bool bit = true;
  auto candidate = meta::any::copy_from_raw(registry.resolve<bool>(), &bit);
  CHECK_FALSE(slot.set(std::move(candidate)));
  CHECK(candidate);
  CHECK_FALSE(values[0]);
}

TEST_CASE("可写 span 对象的只读元素保持可读并拒绝写入", "[meta]") {
  auto registry = meta::registry_builder{}.build().value();
  const int value = 9;
  std::span<const int> view{&value, 1};
  auto host = meta::make_any_ref(registry.resolve<decltype(view)>(), view);
  auto sequence = host.capability<meta::cap::sequence, meta::cap::access::read_write>();
  REQUIRE(sequence);
  auto slot = sequence->at(0);
  REQUIRE(slot.available());
  REQUIRE(slot.const_borrowable());
  REQUIRE(slot.readable());
  CHECK_FALSE(slot.writable());
  CHECK_FALSE(slot.borrowable());
  auto copy = slot.read();
  REQUIRE(copy);
  CHECK(*copy->try_cast<const int>() == 9);
}
} // namespace

TEST_CASE("可空值位置在元素重建后重新定位，写入不创建元素", "[meta][capability]") {
  namespace cap = caors::meta::cap;
  std::optional<int> host;
  auto ref = caors::meta::make_any_ref(host);
  auto view = ref.capability<cap::optional, cap::access::read_write>();
  REQUIRE(view);
  auto location = view->value();
  REQUIRE(location.valid());
  CHECK_FALSE(location.available());
  auto candidate = caors::meta::make_any<int>(24);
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
  auto wrong = caors::meta::make_any<bool>(true);
  CHECK_FALSE(view->emplace(std::move(wrong)));
  CHECK(wrong);
  host.emplace(49);
  CHECK(location.try_borrow_const().data() == std::addressof(*host));
}

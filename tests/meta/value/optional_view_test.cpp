// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
#include "caors/meta/cap/optional/model.h"
#include "caors/meta/cap/optional/std.h"
#include "meta_value_test_common.h"
#include <optional>

using namespace caors::tests::meta_value;

TEST_CASE("可写 optional 中的只读元素不提供可写借用", "[meta][optional]") {
  namespace cap = caors::meta::cap;
  std::optional<const int> value{42};
  using traits = cap::optional_traits<decltype(value)>;
  const auto binding = cap::model<cap::optional, traits>::make();
  CHECK(binding.ops.value_const(&value) == &*value);
  CHECK(binding.ops.value == nullptr);
}

TEST_CASE("optional 只读和可写入口分别接受对应宿主", "[meta][optional]") {
  namespace cap = caors::meta::cap;
  std::optional<int> value{42};
  using traits = cap::optional_traits<decltype(value)>;
  const auto binding = cap::model<cap::optional, traits>::make();
  const auto& readonly = value;
  REQUIRE(binding.ops.value_const);
  REQUIRE(binding.ops.value);
  CHECK(binding.ops.value_const(&readonly) == &*value);
  CHECK(binding.ops.value(&value) == &*value);
}

TEST_CASE("只有可空值协议宿主提供 optional 视图", "[meta]") {
  namespace cap = caors::meta::cap;
  indirect_value_holder holder;
  CHECK_FALSE(caors::meta::make_any_ref(holder.pointer).capability<cap::optional>());
  CHECK_FALSE(caors::meta::make_any_ref(holder.unique).capability<cap::optional>());
  CHECK_FALSE(caors::meta::make_any_ref(holder.weak).capability<cap::optional>());

  auto optional = caors::meta::make_any_ref(holder.optional)
                      .capability<cap::optional, cap::access::read_write>();
  REQUIRE(optional);
  auto slot = optional->value();
  REQUIRE(slot.try_borrow().try_cast<int>());
  CHECK(slot.try_borrow().try_set(31));
  CHECK(holder.optional == 31);
  REQUIRE(optional->reset());
  CHECK_FALSE(slot.available());
  CHECK_FALSE(holder.optional.has_value());
}

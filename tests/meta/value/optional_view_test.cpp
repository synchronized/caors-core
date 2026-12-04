// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
#include "meta_value_test_common.h"

using namespace caors::tests::meta_value;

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
  REQUIRE(slot.try_borrow().try_get_mutable<int>());
  CHECK(slot.try_borrow().try_set(31));
  CHECK(holder.optional == 31);
  REQUIRE(optional->reset());
  CHECK_FALSE(slot.available());
  CHECK_FALSE(holder.optional.has_value());
}

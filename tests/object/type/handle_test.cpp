// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "object_test_common.h"

using namespace caors::tests::object;

TEST_CASE("object - handles carry identity without owning instances", "[object]") {
  runtime_actor instance;

  const caors::objects::handle handle{instance.id(), instance.type_id()};
  CHECK(handle);
  CHECK(handle.id() == instance.id());
  CHECK(handle.type() == instance.type_id());
  CHECK(handle == caors::objects::handle{instance.id(), instance.type_id()});
  CHECK(handle != caors::objects::handle{caors::object_id{999}, instance.type_id()});

  caors::objects::typed_handle<runtime_actor> typed{instance};
  CHECK(typed);
  CHECK(typed.handle() == handle);
  CHECK(typed == handle);

  const caors::objects::typed_handle<runtime_actor> from_handle{handle};
  CHECK(from_handle.id() == handle.id());
  CHECK(from_handle.type() == handle.type());
  CHECK(from_handle.handle() == handle);

  typed.reset();
  CHECK_FALSE(typed);
  CHECK(typed.handle() == caors::objects::handle{});
}

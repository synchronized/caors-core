// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/meta/value.h>

#if __has_include("caors/meta/value/variant.h")
#error "Meta 值入口不应引入旧序列化 DOM"
#endif

#include <catch2/catch_all.hpp>

TEST_CASE("headers - meta value umbrella exposes complete value module", "[headers]") {
  caors::meta::any value = caors::meta::make_any<int>(7);
  REQUIRE(value.valid());

  caors::meta::any_ref ref = value.borrow();
  REQUIRE(ref.valid());
  CHECK(ref.matches_type(value));
}

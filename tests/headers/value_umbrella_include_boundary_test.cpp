// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/meta/value.h>

#if __has_include("caors/meta/value/variant.h")
#error "Meta 值入口不应引入旧序列化 DOM"
#endif

#include <catch2/catch_all.hpp>

TEST_CASE("headers - meta value umbrella exposes complete value module", "[headers]") {
  caors::meta::any value = caors::meta::any::from(7);
  REQUIRE(value.valid());

  caors::meta::any_ref ref = value.ref();
  REQUIRE(ref.valid());
  CHECK(ref.matches_type(value));

  const caors::meta::value data{true};
  REQUIRE(data.try_as_bool());
  CHECK(*data.try_as_bool());
}

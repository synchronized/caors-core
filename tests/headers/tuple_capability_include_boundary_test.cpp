// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/meta/cap/tuple.h>

#include <catch2/catch_all.hpp>

TEST_CASE("headers - tuple capability exposes its views", "[headers]") {
  caors::meta::cap::tuple::view_type<caors::meta::cap::access::read_only> tuple{};

  CHECK_FALSE(tuple.valid());
}

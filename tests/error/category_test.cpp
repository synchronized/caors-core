// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/serialization/error.h"

#include <catch2/catch_all.hpp>

TEST_CASE("相同数值的模块错误保持独立，第三方标准分类可透传", "[error]") {
  using caors::meta::registration_errc;
  const caors::error registration = registration_errc::invalid_argument;
  const caors::error schema = caors::serialization::errc::invalid_argument;
  REQUIRE(registration.value() == schema.value());
  CHECK(registration != schema);
  CHECK(registration == caors::error{registration.code()});
  CHECK(schema == caors::error{schema.code()});
  const caors::error system = std::make_error_code(std::errc::permission_denied);
  CHECK(system.code() == std::errc::permission_denied);
  CHECK(caors::error{registration_errc::success} == caors::error{});
  const caors::error pending = caors::errc::pending;
  CHECK(caors::error{pending.code()} == pending);
}

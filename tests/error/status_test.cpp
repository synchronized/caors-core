// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/error.h"
#include "caors/serialization/error.h"

#include <catch2/catch_all.hpp>
#include <type_traits>

TEST_CASE("Base 错误支持常量求值，序列化失败保留标准分类", "[error]") {
  constexpr caors::error ok{};
  static_assert(ok.ok() && !ok.failed() && !std::is_constructible_v<bool, caors::error>);
  static_assert(caors::error{caors::errc::unsupported} == caors::errc::unsupported);
  const caors::error failed{caors::serialization::errc::unsupported};
  CHECK(failed.failed());
  CHECK(failed.code() == caors::serialization::errc::unsupported);
  CHECK(failed.code().message() == "unsupported");
}

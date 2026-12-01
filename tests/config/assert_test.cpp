// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/assert.h"
#include "caors/core/unique_function.h"

#include <catch2/catch_all.hpp>

#include <cstdlib>
#include <exception>

namespace {
constexpr int assert_evaluations() {
  int count = 0;
  CAORS_ASSERT(++count == 1);
  return count;
}

#ifdef NDEBUG
static_assert(assert_evaluations() == 0);
#else
static_assert(assert_evaluations() == 1);
#endif

static_assert([] {
  int count = 0;
  return CAORS_VERIFY(++count == 1) && count == 1;
}());
} // namespace

TEST_CASE("base - verify reports a false condition and evaluates it once", "[config]") {
  int count = 0;
  CHECK_FALSE(CAORS_VERIFY(++count == 0));
  CHECK(count == 1);
}

// 由 CTest 单独启动，终止处理器的退出码区分 terminate 和普通返回。
TEST_CASE("base - fatal terminates after reporting its location", "[.fatal-probe]") {
  std::set_terminate([] { std::_Exit(73); });
  CAORS_FATAL("fatal probe");
}

TEST_CASE("Core 空可调用对象触发致命诊断", "[.empty-function-probe]") {
  std::set_terminate([] { std::_Exit(73); });
  caors::core::unique_function<void()> empty;
  empty();
}

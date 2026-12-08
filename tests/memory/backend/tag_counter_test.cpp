// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../../../src/caors/memory/cumulative_counter.h"

#include <catch2/catch_all.hpp>

#include <atomic>
#include <cstdint>
#include <limits>

TEST_CASE("标签累计次数跨越 32 位边界并在 64 位上限停止", "[memory]") {
  using caors::memory::detail::add_saturating;
  constexpr auto web_limit = std::numeric_limits<std::uint32_t>::max();
  std::atomic<std::uint64_t> count{web_limit};
  add_saturating(count, 1);
  CHECK(count.load() == std::uint64_t{web_limit} + 1);

  constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
  count.store(maximum - 1);
  add_saturating(count, 1);
  REQUIRE(count.load() == maximum);
  count.store(maximum - 8);
  add_saturating(count, 9);
  REQUIRE(count.load() == maximum);
  add_saturating(count, 1);
  CHECK(count.load() == maximum);
}

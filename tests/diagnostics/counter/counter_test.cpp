// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/counter.h"
#include "caors/platform/config.h"

#include <catch2/catch_all.hpp>
#include <limits>
#if CAORS_HAS_BACKGROUND_THREADS
#include <thread>
#endif

TEST_CASE("计数器区分精确上限与溢出", "[diagnostics][counter]") {
  constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
  caors::diagnostics::counter drops;
  CHECK(drops.snapshot().value == 0);
  drops.add(maximum - 1);
  drops.add();
  drops.add(0);
  CHECK(drops.snapshot().value == maximum);
  CHECK_FALSE(drops.snapshot().overflowed);
  drops.add();
  drops.add(17);
  CHECK(drops.snapshot().value == maximum);
  CHECK(drops.snapshot().overflowed);

  caors::diagnostics::counter bursts;
  bursts.add(2);
  bursts.add(maximum);
  CHECK(bursts.snapshot().value == maximum);
  CHECK(bursts.snapshot().overflowed);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("并发累加保留所有增量并在越界后饱和", "[diagnostics][counter]") {
  constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
  caors::diagnostics::counter calls, drops;
  drops.add(maximum - 1000);
  auto record = [&] {
    for (unsigned i = 0; i != 1000; ++i) {
      calls.add();
      drops.add();
    }
  };
  std::thread worker{record};
  record();
  worker.join();
  CHECK(calls.snapshot().value == 2000);
  CHECK_FALSE(calls.snapshot().overflowed);
  CHECK(drops.snapshot().value == maximum);
  CHECK(drops.snapshot().overflowed);
}
#endif

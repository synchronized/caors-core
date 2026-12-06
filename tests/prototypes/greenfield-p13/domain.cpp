// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "domain.h"

#include <atomic>
#include <limits>
#include <stdexcept>

namespace p13 {
std::uint64_t next_domain() {
  static std::atomic<std::uint64_t> last{0};
  auto value = last.load(std::memory_order_relaxed);
  do {
    if (value == std::numeric_limits<std::uint64_t>::max())
      throw std::overflow_error("域编号耗尽");
  } while (!last.compare_exchange_weak(value, value + 1, std::memory_order_relaxed));
  return value + 1;
}
} // namespace p13

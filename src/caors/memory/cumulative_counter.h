// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace caors::memory::detail {

inline void add_saturating(std::atomic<std::uint64_t>& count, std::uint64_t amount) noexcept {
  constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
  auto current = count.load(std::memory_order_relaxed);
  while (current != maximum) {
    const auto next = amount > maximum - current ? maximum : current + amount;
    if (count.compare_exchange_weak(current, next, std::memory_order_relaxed))
      return;
  }
}

} // namespace caors::memory::detail

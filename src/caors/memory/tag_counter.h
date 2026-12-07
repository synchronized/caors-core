// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace caors::memory::detail {

inline void increment_tag_count(std::atomic<std::uint64_t>& count) noexcept {
  auto value = count.load(std::memory_order_relaxed);
  while (value != std::numeric_limits<std::uint64_t>::max() &&
         !count.compare_exchange_weak(value, value + 1, std::memory_order_relaxed)) {
  }
}

} // namespace caors::memory::detail

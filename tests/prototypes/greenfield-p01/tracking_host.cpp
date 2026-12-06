// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"
#include "caors/memory/debug_tracking.h"

#include <array>

namespace p01 {
unsigned host_calls() noexcept;
}

int main() {
  const auto before = caors::base::statistics({});
  const auto hooks = p01::host_calls();
  std::array<void*, 256> blocks{};
  {
    caors::memory::debug_tracking_resource tracker;
    for (auto& block : blocks)
      block = tracker.allocate(64, 16);
    for (auto* block : blocks)
      tracker.deallocate(block, 64, 16);
    if (tracker.has_leaks())
      return 1;
  }
  const auto after = caors::base::statistics({});
  return after.allocation_count - before.allocation_count == blocks.size() &&
                 after.deallocation_count - before.deallocation_count == blocks.size() &&
                 after.live_bytes == before.live_bytes && p01::host_calls() == hooks
             ? 0
             : 1;
}

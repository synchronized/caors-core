// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/detail/heap_upstream.h"
#include "caors/memory/debug_tracking.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

namespace {
constexpr std::size_t width = 256, batches = 32, samples = 101;

double measure(std::pmr::memory_resource& resource) {
  std::array<void*, width> blocks{};
  const auto start = std::chrono::steady_clock::now();
  for (std::size_t n = 0; n < batches; ++n) {
    for (auto& block : blocks)
      block = resource.allocate(64, 16);
    for (auto* block : blocks)
      resource.deallocate(block, 64, 16);
  }
  const std::chrono::duration<double, std::nano> elapsed = std::chrono::steady_clock::now() - start;
  return elapsed.count() / (width * batches);
}
} // namespace

int main() {
  auto& native = caors::base::detail::heap_upstream();
  caors::memory::tracking_resource counts(&native);
  caors::memory::debug_tracking_resource indexed(
      &native, {.guard_size = 0, .fill_on_allocate = false, .fill_on_deallocate = false});
  const std::array<std::pmr::memory_resource*, 4> resources{std::pmr::new_delete_resource(),
                                                            &native, &counts, &indexed};
  const std::array names{"standard", "native", "counts", "indexed"};
  std::array<std::array<double, samples>, 4> times{};
  // 各路径独立预热，每轮轮换起始路径，分位数按每个样本内的平均耗时计算。
  for (auto* resource : resources)
    (void)measure(*resource);
  for (std::size_t round = 0; round < samples; ++round) {
    for (std::size_t offset = 0; offset < resources.size(); ++offset) {
      const auto i = (round + offset) % resources.size();
      times[i][round] = measure(*resources[i]);
    }
  }
  for (std::size_t i = 0; i < resources.size(); ++i) {
    auto& values = times[i];
    std::sort(values.begin(), values.end());
    std::printf("%s ns/pair p50=%.2f p95=%.2f p99=%.2f median_Mpairs/s=%.2f\n", names[i],
                values[50], values[95], values[99], 1000.0 / values[50]);
  }
  const auto pairs = width * batches * (samples + 1);
  return counts.statistics().deallocation_count == pairs &&
                 indexed.debug_statistics().memory.deallocation_count == pairs &&
                 !indexed.has_leaks()
             ? 0
             : 1;
}

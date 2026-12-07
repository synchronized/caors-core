// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/memory/tracking.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <semaphore>
#include <string_view>
#include <vector>

namespace {

void require(bool success) {
  if (!success) {
    std::cerr << "调度器基准校验失败\n";
    std::exit(EXIT_FAILURE);
  }
}

template <typename Operation> void measure(std::string_view name, Operation operation) {
  constexpr std::size_t iterations = 10'000;
  caors::tracking_resource tracking{&caors::memory::default_resource()};
  operation(&tracking);
  const auto statistics = tracking.statistics();
  require(statistics.bytes_in_use == 0);
  std::vector<std::int64_t> samples;
  samples.reserve(iterations);
  const auto total_begin = std::chrono::steady_clock::now();
  for (std::size_t index = 0; index < iterations; ++index) {
    const auto begin = std::chrono::steady_clock::now();
    operation(&caors::memory::default_resource());
    samples.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(
                          std::chrono::steady_clock::now() - begin)
                          .count());
  }
  const auto elapsed =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - total_begin);
  std::ranges::sort(samples);
  std::cout << name << " allocations=" << statistics.allocation_count
            << " bytes=" << statistics.bytes_allocated << " live=" << statistics.bytes_in_use
            << " p50_ns=" << samples[iterations / 2] << " p95_ns=" << samples[iterations * 95 / 100]
            << " operations_per_second=" << static_cast<double>(iterations) / elapsed.count()
            << '\n';
}

} // namespace

int main() {
  using namespace caors::execution;
  measure("manual.lifecycle", [](caors::memory::memory_resource* resource) {
    manual_executor queue{1, 0, *resource};
    bool ran{};
    require(queue.try_post(work_item{*resource, [&]() noexcept { ran = true; }}).has_value());
    require(queue.poll() == 1 && ran);
  });
  manual_executor queue{1, 0};
  measure("manual.post_poll", [&](caors::memory::memory_resource* resource) {
    bool ran{};
    require(queue.try_post(work_item{*resource, [&]() noexcept { ran = true; }}).has_value());
    require(queue.poll() == 1 && ran);
  });
  thread_pool pool{{.worker_count = 1, .queue_capacity = 2}};
  measure("pool.roundtrip", [&](caors::memory::memory_resource* resource) {
    std::binary_semaphore done{0};
    require(pool.try_post(work_item{*resource, []() noexcept {}}).has_value());
    require(pool.try_post(work_item{[&]() noexcept { done.release(); }}).has_value());
    done.acquire();
  });
}

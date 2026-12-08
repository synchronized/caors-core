// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/integration/execution_diagnostics.h"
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

constexpr std::size_t iterations = 10'000;

template <typename Operation> void measure(std::string_view name, Operation operation) {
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

struct counting_trace_sink final : caors::diagnostics::trace_sink {
  std::size_t records = 0;
  void write(const caors::diagnostics::trace_event&) override { ++records; }
};

} // namespace

int main() {
  using namespace caors::execution;
  measure("manual.lifecycle", [](caors::memory::memory_resource* resource) {
    manual_executor queue{1, 0, *resource};
    bool ran{};
    require(queue.try_post(work_item{*resource, [&]() noexcept { ran = true; }}).has_value());
    require(queue.poll() == 1 && ran);
  });
  caors::tracking_resource queue_resource;
  counting_trace_sink sink;
  caors::integration::execution_trace observer{sink, "manual"};
  manual_executor queue{1, 0, queue_resource};
  const auto setup_allocations = queue_resource.statistics().allocation_count;
  auto post_poll = [&](caors::memory::memory_resource* resource) {
    bool ran{};
    require(queue.try_post(work_item{*resource, [&]() noexcept { ran = true; }}).has_value());
    require(queue.poll() == 1 && ran);
  };
  measure("manual.post_poll", post_poll);
  require(sink.records == 0);
  queue.set_work_observer(&observer);
  measure("manual.post_poll.trace", post_poll);
  require(sink.records == iterations + 1);
  require(queue_resource.statistics().allocation_count == setup_allocations);
  queue.set_work_observer(nullptr);
  thread_pool pool{{.worker_count = 1, .queue_capacity = 2}};
  measure("pool.roundtrip", [&](caors::memory::memory_resource* resource) {
    std::binary_semaphore done{0};
    require(pool.try_post(work_item{*resource, []() noexcept {}}).has_value());
    require(pool.try_post(work_item{[&]() noexcept { done.release(); }}).has_value());
    done.acquire();
  });
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "support/benchmark_support.h"

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <coroutine>
#include <cstdlib>
#include <iostream>
#include <utility>
#include <vector>

namespace caors::benchmarks {
namespace {

constexpr std::size_t waiter_count = 4;
constexpr std::size_t latency_batch_width = 16;

struct latency_summary {
  std::uint64_t p50_nanoseconds = 0;
  std::uint64_t p95_nanoseconds = 0;
  std::uint64_t maximum_nanoseconds = 0;
};

async::task<void> wait_once(async::shared_operation<void> operation) { co_await operation; }

void run_waits(std::size_t iterations, caors::memory::memory_resource* resource, std::size_t count,
               bool early) {
  async::async_runtime runtime{{.resource = *resource}};
  execution::manual_executor queue{count, count, *resource};
  for (std::size_t i = 0; i < iterations; ++i) {
    auto completion = async::make_completion(runtime);
    if (!completion)
      std::abort();
    if (early && !completion->first.try_set_value())
      std::abort();
    for (std::size_t n = 0; n < count; ++n)
      if (!runtime.root_scope().spawn(wait_once(completion->second),
                                      execution::executor_ref{queue}))
        std::abort();
    if (queue.poll() != count)
      std::abort();
    if (!early && (!completion->first.try_set_value() || queue.poll() != count))
      std::abort();
    if (!runtime.drained())
      std::abort();
  }
}

template <typename Operation>
[[nodiscard]] latency_summary sample_latency(std::size_t iterations, Operation&& operation) {
  const std::size_t batch_count = (iterations + latency_batch_width - 1) / latency_batch_width;
  std::vector<std::uint64_t> samples;
  samples.reserve(batch_count);
  std::size_t completed = 0;
  while (completed < iterations) {
    const std::size_t width = std::min(latency_batch_width, iterations - completed);
    const auto begin = std::chrono::steady_clock::now();
    operation(width);
    const auto end = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    samples.push_back(static_cast<std::uint64_t>(elapsed) / width);
    completed += width;
  }

  std::ranges::sort(samples);
  const std::size_t last = samples.size() - 1;
  return {samples[last * 50 / 100], samples[last * 95 / 100], samples[last]};
}

template <typename Operation>
void benchmark_wait_case(std::string_view name, std::size_t iterations, Operation&& operation) {
  tracking_resource tracking{&caors::memory::default_resource()};
  operation(iterations, &tracking);
  print_memory_statistics(name, tracking.statistics(), iterations);

  const latency_summary latency = sample_latency(
      iterations, [&](std::size_t count) { operation(count, &caors::memory::default_resource()); });
  std::cout << name << ": samples=" << (iterations + latency_batch_width - 1) / latency_batch_width
            << " batch_width=" << latency_batch_width << " p50_ns=" << latency.p50_nanoseconds
            << " p95_ns=" << latency.p95_nanoseconds << " max_ns=" << latency.maximum_nanoseconds
            << '\n';
}

} // namespace

void benchmark_async_completions(std::size_t iterations) {
  benchmark_wait_case("async.completion.ready", iterations,
                      [](auto n, auto* r) { run_waits(n, r, 1, true); });
  benchmark_wait_case("async.completion.single_waiter", iterations,
                      [](auto n, auto* r) { run_waits(n, r, 1, false); });
  benchmark_wait_case("async.completion.four_waiters", iterations,
                      [](auto n, auto* r) { run_waits(n, r, waiter_count, false); });
}

} // namespace caors::benchmarks

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/debug_tracking.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {
using tracker = caors::memory::debug_tracking_resource;
using clock_type = std::chrono::steady_clock;
constexpr std::size_t width = 16, rounds = 512, warmup = 16;
thread_local std::chrono::nanoseconds::rep* sample = nullptr;
thread_local std::size_t remaining = 0;

void exercise(tracker& source, std::size_t count) {
  std::array<void*, width> blocks{};
  for (std::size_t n = 0; n < count; ++n) {
    for (auto& block : blocks)
      block = source.allocate(64, 16);
    for (auto* block : blocks)
      source.deallocate(block, 64, 16);
  }
}

bool distribution(unsigned workers) {
  tracker source(std::pmr::new_delete_resource(),
                 {.guard_size = 0, .fill_on_allocate = false, .fill_on_deallocate = false});
  constexpr auto per_worker = 2 * width * rounds;
  std::vector<std::chrono::nanoseconds::rep> waits(workers * per_worker);
  std::vector<std::thread> threads;
  clock_type::time_point start, end;
  std::barrier ready(workers, [&]() noexcept { start = clock_type::now(); });
  std::barrier done(workers, [&]() noexcept { end = clock_type::now(); });
  for (unsigned i = 0; i < workers; ++i) {
    threads.emplace_back([&, i] {
      exercise(source, warmup);
      ready.arrive_and_wait();
      sample = waits.data() + i * per_worker;
      remaining = per_worker;
      exercise(source, rounds);
      if (remaining != 0)
        std::abort();
      sample = nullptr;
      done.arrive_and_wait();
    });
  }
  for (auto& thread : threads)
    thread.join();
  std::sort(waits.begin(), waits.end());
  auto percentile = [&](std::size_t p) { return waits[(waits.size() * p + 99) / 100 - 1]; };
  const double seconds = std::chrono::duration<double>(end - start).count();
  std::printf("workers=%u samples=%zu lock_ns=%lld/%lld/%lld Mpairs/s=%.3f\n", workers,
              waits.size(), static_cast<long long>(percentile(50)),
              static_cast<long long>(percentile(95)), static_cast<long long>(percentile(99)),
              waits.size() / (2e6 * seconds));
  const auto stats = source.debug_statistics();
  return stats.memory.allocation_count == workers * width * (warmup + rounds) &&
         stats.memory.deallocation_count == stats.memory.allocation_count && !source.has_leaks();
}

struct observer_context {
  tracker& source;
  std::barrier<> rendezvous{2};
  std::atomic<unsigned> notifications{0};
};

void observe(tracker::event_kind kind, std::size_t, std::size_t, void* data) noexcept {
  auto& ctx = *static_cast<observer_context*>(data);
  ++ctx.notifications;
  if (kind == tracker::event_kind::allocated) {
    // 两线程必须同时进入外层回调，同线程的两个嵌套通知必须丢弃。
    ctx.rendezvous.arrive_and_wait();
    ctx.source.deallocate(ctx.source.allocate(8, 8), 8, 8);
  }
}

bool independent_threads() {
  tracker source;
  observer_context ctx{source};
  source.set_event_observer(observe, &ctx);
  auto allocate_pair = [&] { source.deallocate(source.allocate(64, 16), 64, 16); };
  std::thread first(allocate_pair), second(allocate_pair);
  first.join();
  second.join();
  source.set_event_observer(nullptr);
  return ctx.notifications == 4 && source.dropped_events() == 4 &&
         source.debug_statistics().memory.deallocation_count == 4 && !source.has_leaks();
}
} // namespace

namespace p01 {
void record_lock_wait(std::chrono::nanoseconds elapsed) noexcept {
  if (sample) {
    if (!remaining)
      std::abort();
    --remaining;
    *sample++ = elapsed.count();
  }
}
} // namespace p01

int main() {
  if (!independent_threads())
    return 1;
  for (unsigned i = 0; i < 3; ++i)
    if (!distribution(1) || !distribution(4))
      return 1;
  return 0;
}

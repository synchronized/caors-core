// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/thread_pool.h"
#include "caors/integration/execution_diagnostics.h"
#include "caors/memory/tracking.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <semaphore>
#include <string_view>
#include <utility>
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
  caors::tracking_resource tracking{&caors::default_resource()};
  operation(&tracking);
  const auto statistics = tracking.statistics();
  require(statistics.bytes_in_use == 0);
  std::vector<std::int64_t> samples;
  samples.reserve(iterations);
  const auto total_begin = std::chrono::steady_clock::now();
  for (std::size_t index = 0; index < iterations; ++index) {
    const auto begin = std::chrono::steady_clock::now();
    operation(&caors::default_resource());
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

struct counting_trace_sink final : caors::trace_sink {
  std::size_t records = 0;
  void write(const caors::trace_event&) override { ++records; }
};

namespace continuations {
using namespace caors;
using clock_type = std::chrono::steady_clock;
constexpr std::size_t fanout = 64;
constexpr std::size_t samples = 5000;
enum class strategy { grow, fixed, host_drain, channel };

continuation_slots slots_for(strategy policy) {
  if (policy == strategy::grow)
    return {};
  return continuation_slots{policy == strategy::fixed ? fanout : 0};
}

struct fixture {
  strategy policy;
  caors::memory_resource& resource;
  manual_executor home;
  std::optional<manual_executor> channel;
  std::array<continuation_permit, fanout> permits;
  std::size_t completed{};
  bool marker{};

  fixture(strategy mode, caors::memory_resource& memory)
      : policy(mode), resource(memory), home(1, slots_for(mode), memory) {
    if (policy == strategy::channel)
      channel.emplace(fanout, 0, memory);
  }

  void prepare() {
    completed = 0;
    marker = false;
    require(home.try_post(work_item{resource, [this]() noexcept { marker = true; }}).has_value());
  }

  void admit() {
    if (policy == strategy::grow || policy == strategy::fixed) {
      for (auto& permit : permits) {
        auto next = home.reserve_continuation();
        require(next.has_value());
        permit = std::move(*next);
      }
    }
  }

  // 普通队列已满，只有宿主主动推进的方案允许在提交过程中执行回调。
  void deliver() {
    for (auto& permit : permits) {
      work_item item{resource, [this]() noexcept { ++completed; }};
      if (policy == strategy::channel) {
        require(channel->try_post(std::move(item)).has_value());
      } else if (policy == strategy::host_drain) {
        auto posted = home.try_post(std::move(item));
        if (!posted) {
          require(posted.error() == submit_error::full && home.poll() == 1);
          require(home.try_post(std::move(item)).has_value());
        }
      } else {
        require(permit.try_post(std::move(item)).has_value());
      }
    }
    require(marker == (policy == strategy::host_drain));
    home.poll();
    if (channel)
      channel->poll();
    require(marker && completed == fanout);
  }
};

void account(strategy policy, std::string_view name) {
  caors::tracking_resource memory;
  {
    fixture f{policy, memory};
    auto setup = memory.statistics();
    f.prepare();
    f.admit();
    auto admitted = memory.statistics();
    f.deliver();
    auto delivered = memory.statistics();
    f.prepare();
    f.admit();
    f.deliver();
    auto reused = memory.statistics();
    std::cout << name << " setup_alloc=" << setup.allocation_count
              << " setup_bytes=" << setup.bytes_in_use
              << " first_admit_alloc=" << admitted.allocation_count - setup.allocation_count
              << " first_admit_bytes=" << admitted.bytes_allocated - setup.bytes_allocated
              << " first_delivery_alloc=" << delivered.allocation_count - admitted.allocation_count
              << " reuse_alloc=" << reused.allocation_count - delivered.allocation_count
              << " retained=" << reused.bytes_in_use << '\n';
  }
  require(memory.statistics().bytes_in_use == 0);
}

struct timings {
  std::vector<std::int64_t> admission, delivery, total;
  timings() {
    admission.reserve(samples);
    delivery.reserve(samples);
    total.reserve(samples);
  }
  static auto ns(clock_type::duration elapsed) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
  }
  void measure(fixture& f) {
    f.prepare();
    auto start = clock_type::now();
    f.admit();
    auto signal = clock_type::now();
    f.deliver();
    auto end = clock_type::now();
    admission.push_back(ns(signal - start));
    delivery.push_back(ns(end - signal));
    total.push_back(ns(end - start));
  }
  void report(std::string_view name, bool reserved) {
    auto print = [](std::string_view phase, auto& data) {
      std::ranges::sort(data);
      std::cout << ' ' << phase << "_p50_ns=" << data[samples / 2 - 1] << ' ' << phase
                << "_p99_ns=" << data[samples * 99 / 100 - 1];
    };
    std::cout << name;
    if (reserved)
      print("admit", admission);
    print("delivery", delivery);
    print("total", total);
    std::cout << '\n';
  }
};

void compare(strategy policy, std::string_view name) {
  account(policy, name);
  timings warm;
  fixture f{policy, caors::default_resource()};
  for (int i = 0; i < 100; ++i) {
    f.prepare();
    f.admit();
    f.deliver();
  }
  for (std::size_t i = 0; i < samples; ++i)
    warm.measure(f);
  warm.report(name, policy == strategy::grow || policy == strategy::fixed);
  if (policy == strategy::grow) {
    timings first;
    for (std::size_t i = 0; i < samples; ++i) {
      fixture fresh{policy, caors::default_resource()};
      first.measure(fresh);
    }
    first.report("grow.first", true);
  }
}

void run() {
  std::cout << "fanout=" << fanout << " samples=" << samples << '\n';
  compare(strategy::grow, "grow");
  compare(strategy::fixed, "fixed");
  compare(strategy::host_drain, "host_drain");
  compare(strategy::channel, "channel");
}
} // namespace continuations
} // namespace

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view{argv[1]} == "--continuations") {
    continuations::run();
    return EXIT_SUCCESS;
  }
  if (argc != 1) {
    std::cerr << "用法: caors_scheduler_benchmarks [--continuations]\n";
    return EXIT_FAILURE;
  }
  using namespace caors;
  measure("manual.lifecycle", [](caors::memory_resource* resource) {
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
  auto post_poll = [&](caors::memory_resource* resource) {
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
  measure("pool.roundtrip", [&](caors::memory_resource* resource) {
    std::binary_semaphore done{0};
    require(pool.try_post(work_item{*resource, []() noexcept {}}).has_value());
    require(pool.try_post(work_item{[&]() noexcept { done.release(); }}).has_value());
    done.acquire();
  });
}

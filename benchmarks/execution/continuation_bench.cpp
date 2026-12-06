// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/memory/tracking.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>
#include <vector>

namespace {
using namespace caors::execution;
using clock_type = std::chrono::steady_clock;
constexpr std::size_t fanout = 64;
constexpr std::size_t samples = 5000;
enum class strategy { grow, fixed, host_drain, channel };

void require(bool ok) {
  if (!ok) {
    std::cerr << "续体基准校验失败\n";
    std::exit(EXIT_FAILURE);
  }
}

continuation_slots slots_for(strategy policy) {
  if (policy == strategy::grow)
    return {};
  return continuation_slots{policy == strategy::fixed ? fanout : 0};
}

struct fixture {
  strategy policy;
  manual_executor home;
  std::optional<manual_executor> channel;
  std::array<continuation_permit, fanout> permits;
  std::size_t completed{};
  bool marker{};

  fixture(strategy mode, caors::memory_resource& memory)
      : policy(mode), home(1, slots_for(mode), memory) {
    if (policy == strategy::channel)
      channel.emplace(fanout, 0, memory);
  }

  void prepare() {
    completed = 0;
    marker = false;
    require(home.try_post(work_item{[this]() noexcept { marker = true; }}).has_value());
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

  void deliver() {
    for (auto& permit : permits) {
      work_item item{[this]() noexcept { ++completed; }};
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
  void report(std::string_view name) {
    auto print = [](std::string_view phase, auto& data) {
      std::ranges::sort(data);
      std::cout << ' ' << phase << "_p50_ns=" << data[samples / 2 - 1] << ' ' << phase
                << "_p99_ns=" << data[samples * 99 / 100 - 1];
    };
    std::cout << name;
    print("admit", admission);
    print("delivery", delivery);
    print("total", total);
    std::cout << '\n';
  }
};

void measure(strategy policy, std::string_view name) {
  account(policy, name);
  timings warm;
  fixture f{policy, caors::base::default_resource()};
  for (int i = 0; i < 100; ++i) {
    f.prepare();
    f.admit();
    f.deliver();
  }
  for (std::size_t i = 0; i < samples; ++i)
    warm.measure(f);
  warm.report(name);
  if (policy == strategy::grow) {
    timings first;
    for (std::size_t i = 0; i < samples; ++i) {
      fixture fresh{policy, caors::base::default_resource()};
      first.measure(fresh);
    }
    first.report("grow.first");
  }
}
} // namespace

int main() {
  std::cout << "fanout=" << fanout << " samples=" << samples << '\n';
  measure(strategy::grow, "grow");
  measure(strategy::fixed, "fixed");
  measure(strategy::host_drain, "host_drain");
  measure(strategy::channel, "channel");
}

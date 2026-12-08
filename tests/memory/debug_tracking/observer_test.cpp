// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/debug_tracking.h"
#include "caors/platform/config.h"

#include <catch2/catch_all.hpp>
#if CAORS_HAS_BACKGROUND_THREADS
#include <barrier>
#include <thread>
#endif

namespace {
using resource = caors::memory::debug_tracking_resource;
using event_kind = resource::event_kind;

struct nested_observer {
  resource first, second;
  unsigned received = 0;
  bool valid = true;

  static void receive(event_kind kind, std::size_t size, std::size_t alignment,
                      void* context) noexcept {
    auto& self = *static_cast<nested_observer*>(context);
    ++self.received;
    std::size_t live = 0;
    self.first.for_each_live_allocation(
        [](const caors::memory::memory_debug_record&, void* n) { ++*static_cast<std::size_t*>(n); },
        &live);
    self.valid &= size == 1 && alignment == 16 && live == (kind == event_kind::allocated ? 1U : 0U);
    for (auto* target : {&self.first, &self.second}) {
      auto* ptr = target->allocate(8, 8);
      target->deallocate(ptr, 8, 8);
    }
  }
};
} // namespace

TEST_CASE("内存观察器可在锁外读索引，跨资源递归只抑制通知", "[memory][observer]") {
  nested_observer state;
  state.first.set_event_observer(nested_observer::receive, &state);
  state.second.set_event_observer(nested_observer::receive, &state);
  CHECK_FALSE(state.first.try_allocate_debug(8, 3, nullptr));
  auto* ptr = state.first.allocate(0, 16);
  state.first.deallocate(ptr, 0, 16);
  CHECK(state.valid);
  CHECK(state.received == 2);
  CHECK(state.first.dropped_events() == 4);
  CHECK(state.second.dropped_events() == 4);
  CHECK(state.first.debug_statistics().memory.allocation_count == 3);
  CHECK(state.second.debug_statistics().memory.deallocation_count == 2);
  CHECK_FALSE(state.first.has_leaks());
  CHECK_FALSE(state.second.has_leaks());
  state.first.set_event_observer(nullptr);
  auto* unobserved = state.first.allocate(8, 8);
  state.first.deallocate(unobserved, 8, 8);
  CHECK(state.received == 2);
}

#if CAORS_HAS_BACKGROUND_THREADS
TEST_CASE("两个分配线程可以同时进入同一内存观察器", "[memory][observer]") {
  struct concurrent_observer {
    std::barrier<> rendezvous{2};
    resource tracked;
    std::atomic<unsigned> received{0};
  } state;
  state.tracked.set_event_observer(
      [](event_kind kind, std::size_t, std::size_t, void* context) noexcept {
        auto& observer = *static_cast<concurrent_observer*>(context);
        ++observer.received;
        if (kind == event_kind::allocated) {
          observer.rendezvous.arrive_and_wait();
          auto* ptr = observer.tracked.allocate(8, 8);
          observer.tracked.deallocate(ptr, 8, 8);
        }
      },
      &state);
  auto round_trip = [&] {
    auto* ptr = state.tracked.allocate(32, 16);
    state.tracked.deallocate(ptr, 32, 16);
  };
  std::jthread worker{round_trip};
  round_trip();
  worker.join();
  state.tracked.set_event_observer(nullptr);
  CHECK(state.received == 4);
  CHECK(state.tracked.dropped_events() == 4);
  CHECK(state.tracked.debug_statistics().memory.allocation_count == 4);
  CHECK_FALSE(state.tracked.has_leaks());
}
#endif

TEST_CASE("跟踪资源的累计字节可跨越 4 GiB，活动用量仍按实际分配统计", "[memory]") {
  using namespace caors::memory;
  tracking_resource upstream;
  memory_debug_options options;
  options.guard_size = 0;
  options.fill_on_allocate = false;
  options.fill_on_deallocate = false;
  debug_tracking_resource debug{nullptr, options};
  constexpr std::size_t chunk = 1024 * 1024;
  constexpr std::uint64_t rounds = 4097;
  for (std::uint64_t i = 0; i < rounds; ++i) {
    for (memory_resource* resource : {static_cast<memory_resource*>(&upstream),
                                      static_cast<memory_resource*>(&debug)}) {
      void* ptr = resource->allocate(chunk, 16);
      resource->deallocate(ptr, chunk, 16);
    }
  }
  for (auto stats : {upstream.statistics(), debug.debug_statistics().memory}) {
    CHECK(stats.bytes_allocated == rounds * chunk);
    CHECK(stats.bytes_deallocated == rounds * chunk);
    CHECK(stats.allocation_count == rounds);
    CHECK(stats.deallocation_count == rounds);
    CHECK(stats.bytes_in_use == 0);
    CHECK(stats.peak_bytes_in_use == chunk);
  }
}

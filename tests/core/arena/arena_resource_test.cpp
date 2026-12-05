// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/core/arena_resource.h"
#include "caors/memory/tracking.h"
#if CAORS_HAS_EXCEPTIONS
#include "../../failing_resource.h"
#endif

#include <catch2/catch_all.hpp>

#include <array>
#include <barrier>
#include <cstdint>
#include <thread>

TEST_CASE("core - arena resource rewinds nested scopes independently", "[core][arena]") {
  caors::tracking_resource tracking{&caors::base::default_resource()};
  caors::core::arena_resource arena{64, &tracking};

  void* inner_address = nullptr;
  {
    caors::core::arena_scope outer{arena};
    auto* outer_value = static_cast<std::uint32_t*>(
        outer.resource()->allocate(sizeof(std::uint32_t), alignof(std::uint32_t)));
    *outer_value = 42;

    {
      caors::core::arena_scope inner{arena};
      inner_address = inner.resource()->allocate(16, 8);
      REQUIRE(inner_address != nullptr);
      CHECK(arena.active_scope_count() == 2);
    }

    CHECK(*outer_value == 42);
    CHECK(arena.active_scope_count() == 1);

    caors::core::arena_scope reused{arena};
    CHECK(reused.resource()->allocate(16, 8) == inner_address);
  }

  CHECK(arena.active_scope_count() == 0);
  arena.release();
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("core - arena resource satisfies over-aligned allocations", "[core][arena]") {
  caors::core::arena_resource arena{32};
  caors::core::arena_scope scope{arena};

  void* allocation = scope.resource()->allocate(7, 128);

  REQUIRE(allocation != nullptr);
  CHECK(reinterpret_cast<std::uintptr_t>(allocation) % 128 == 0);
}

TEST_CASE("Arena 回滚和重置均复用增长块，显式释放归还全部块", "[core][arena]") {
  caors::tracking_resource upstream;
  caors::core::arena_resource arena{64, &upstream};
  auto* prefix = arena.allocate(16, 8);
  const auto mark = arena.mark();
  auto* large = arena.allocate(4096, 128);
  const auto warm = upstream.statistics();
  arena.rewind(mark);
  CHECK(arena.allocate(4096, 128) == large);
  arena.reset();
  CHECK(arena.statistics().bytes_in_use == 0);
  CHECK(arena.allocate(16, 8) == prefix);
  CHECK(arena.allocate(4096, 128) == large);
  CHECK(upstream.statistics().allocation_count == warm.allocation_count);
  CHECK(upstream.statistics().deallocation_count == 0);
  arena.release();
  CHECK(upstream.statistics().bytes_in_use == 0);
  CHECK(arena.statistics().chunk_count == 0);
}

TEST_CASE("Arena 借用初始缓冲区，增长和释放后仍可使用该缓冲区", "[core][arena]") {
  caors::tracking_resource upstream;
  alignas(64) std::array<std::byte, 128> buffer{};
  caors::core::arena_resource arena{buffer, &upstream};
  auto* first = static_cast<std::byte*>(arena.allocate(128, 64));
  REQUIRE(first == buffer.data());
  *first = std::byte{42};
  CHECK(upstream.statistics().allocation_count == 0);
  {
    caors::core::arena_scope scope{arena};
    auto* extra = arena.allocate(256, 256);
    REQUIRE(reinterpret_cast<std::uintptr_t>(extra) % 256 == 0);
  }
  CHECK(*first == std::byte{42});
  REQUIRE(upstream.statistics().bytes_in_use > 0);
  arena.release();
  CHECK(upstream.statistics().bytes_in_use == 0);
  CHECK(arena.allocate(128, 64) == buffer.data());
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("Arena 增长失败后原标记可回滚并可重新分配", "[core][arena]") {
  for (std::size_t step : {1u, 2u}) {
    caors::tests::failing_resource upstream;
    std::array<std::byte, 16> buffer{};
    caors::core::arena_resource arena{buffer, &upstream};
    auto* prefix = static_cast<std::byte*>(arena.allocate(buffer.size(), 1));
    *prefix = std::byte{42};
    auto mark = arena.mark();
    upstream.fail_at = step;
    REQUIRE_THROWS_AS((void)arena.allocate(128, 64), std::bad_alloc);
    CHECK(upstream.bytes_in_use == 0);
    CHECK(arena.statistics().bytes_in_use == buffer.size());
    CHECK(*prefix == std::byte{42});
    REQUIRE(arena.allocate(128, 64) != nullptr);
    arena.rewind(mark);
    CHECK(arena.statistics().bytes_in_use == buffer.size());
    arena.release();
    CHECK(upstream.bytes_in_use == 0);
  }
}
#endif

TEST_CASE("线程临时 Arena 按线程隔离", "[core][arena]") {
  caors::core::arena_resource* first = nullptr;
  caors::core::arena_resource* second = nullptr;
  std::barrier ready{3};
  std::barrier release{3};

  std::thread first_thread{[&] {
    first = &caors::core::thread_scratch();
    ready.arrive_and_wait();
    release.arrive_and_wait();
  }};
  std::thread second_thread{[&] {
    second = &caors::core::thread_scratch();
    ready.arrive_and_wait();
    release.arrive_and_wait();
  }};

  ready.arrive_and_wait();

  CHECK(first != nullptr);
  CHECK(second != nullptr);
  CHECK(first != second);

  release.arrive_and_wait();
  first_thread.join();
  second_thread.join();
}

TEST_CASE("memory - thread local arena resource releases chunks at thread exit",
          "[core][arena]") {
  caors::tracking_resource tracking{&caors::base::default_resource()};
  bool allocated = false;
  bool observed_live_allocation = false;

  std::thread worker{[&] {
    thread_local caors::core::arena_resource scratch{64, &tracking};
    caors::core::arena_scope scope{scratch};
    allocated = scope.resource()->allocate(4096, 16) != nullptr;
    observed_live_allocation = tracking.statistics().bytes_in_use > 0;
  }};
  worker.join();

  REQUIRE(allocated);
  CHECK(observed_live_allocation);
  CHECK(tracking.statistics().allocation_count > 0);
  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == tracking.statistics().deallocation_count);
}

TEST_CASE("core - arena resource reports scoped allocation statistics", "[core][arena]") {
  caors::core::arena_resource arena{64};

  CHECK(arena.statistics().bytes_in_use == 0);
  CHECK(arena.statistics().chunk_count == 0);

  {
    caors::core::arena_scope outer{arena};
    REQUIRE(outer.resource()->allocate(16, 8) != nullptr);

    const auto outer_statistics = arena.statistics();
    CHECK(outer_statistics.bytes_in_use >= 16);
    CHECK(outer_statistics.peak_bytes_in_use == outer_statistics.bytes_in_use);
    CHECK(outer_statistics.chunk_count == 1);
    CHECK(outer_statistics.peak_chunk_count == 1);
    CHECK(outer_statistics.mark_count == 1);

    {
      caors::core::arena_scope inner{arena};
      REQUIRE(inner.resource()->allocate(4096, 16) != nullptr);

      const auto inner_statistics = arena.statistics();
      CHECK(inner_statistics.bytes_in_use > outer_statistics.bytes_in_use);
      CHECK(inner_statistics.peak_bytes_in_use == inner_statistics.bytes_in_use);
      CHECK(inner_statistics.chunk_count == 2);
      CHECK(inner_statistics.peak_chunk_count == 2);
      CHECK(inner_statistics.large_allocation_count == 1);
      CHECK(inner_statistics.mark_count == 2);
    }

    const auto rewound_statistics = arena.statistics();
    CHECK(rewound_statistics.bytes_in_use == outer_statistics.bytes_in_use);
    CHECK(rewound_statistics.chunk_count == 2);
    CHECK(rewound_statistics.peak_chunk_count == 2);
    CHECK(rewound_statistics.rewind_count == 1);
  }

  const auto completed_statistics = arena.statistics();
  CHECK(completed_statistics.bytes_in_use == 0);
  CHECK(completed_statistics.chunk_count == 2);
  CHECK(completed_statistics.rewind_count == 2);

  arena.reset();
  CHECK(arena.statistics().reset_count == 1);
  CHECK(arena.statistics().chunk_count == 2);
  arena.release();
  CHECK(arena.statistics().release_count == 1);
  CHECK(arena.statistics().chunk_count == 0);
}

TEST_CASE("core - arena resource resets counters without changing current watermarks",
          "[core][arena]") {
  caors::core::arena_resource arena{64};
  caors::core::arena_scope scope{arena};
  REQUIRE(scope.resource()->allocate(24, 8) != nullptr);

  const auto before_reset = arena.statistics();
  arena.reset_statistics();
  const auto after_reset = arena.statistics();

  CHECK(after_reset.bytes_in_use == before_reset.bytes_in_use);
  CHECK(after_reset.peak_bytes_in_use == before_reset.bytes_in_use);
  CHECK(after_reset.chunk_count == before_reset.chunk_count);
  CHECK(after_reset.peak_chunk_count == before_reset.chunk_count);
  CHECK(after_reset.large_allocation_count == 0);
  CHECK(after_reset.mark_count == 0);
  CHECK(after_reset.rewind_count == 0);
  CHECK(after_reset.release_count == 0);
  CHECK(after_reset.reset_count == 0);
}

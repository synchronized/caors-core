// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory.h"

#include <array>
#include <catch2/catch_all.hpp>

TEST_CASE("固定块池交错归还后只释放全空 chunk", "[memory][trim]") {
  caors::tracking_resource upstream(&caors::memory::default_resource());
  caors::fixed_block_pool pool(128, 128, 2, &upstream);
  std::array<std::byte*, 8> blocks{};
  for (auto& p : blocks) {
    p = static_cast<std::byte*>(pool.allocate(128, 128));
    *p = std::byte{42};
  }
  CHECK(pool.trim() == 0);
  for (auto i : {2, 4, 0, 7, 3, 1})
    pool.deallocate(blocks[i], 128, 128);
  const auto allocations = upstream.statistics().allocation_count;
  CHECK(pool.trim() == 2);
  CHECK(upstream.statistics().allocation_count == allocations);
  auto stats = pool.statistics();
  CHECK(stats.used_block_count == 2);
  CHECK(stats.free_block_count == 2);
  CHECK(stats.total_block_count == 4);
  CHECK(stats.chunk_count == 2);
  CHECK(pool.trim() == 0);
  auto* reused = pool.allocate(128, 128);
  CHECK(pool.statistics().chunk_count == 2);
  CHECK(*blocks[5] == std::byte{42});
  CHECK(*blocks[6] == std::byte{42});
  pool.deallocate(reused, 128, 128);
  for (auto i : {5, 6})
    pool.deallocate(blocks[i], 128, 128);
  CHECK(pool.trim() == 2);
  CHECK(upstream.statistics().bytes_in_use == 0);
  CHECK(pool.trim() == 0);
  auto* next = pool.allocate(1, 1);
  pool.deallocate(next, 1, 1);
}

TEST_CASE("分级池回收空闲 chunk 时保留活跃等级和上游直配", "[memory][trim]") {
  caors::tracking_resource upstream(&caors::memory::default_resource());
  caors::size_class_pool_options opts{};
  opts.blocks_per_chunk = 2;
  caors::size_class_pool_resource pool(opts, &upstream);
  auto* small = static_cast<std::byte*>(pool.allocate(16, 8));
  auto* medium = pool.allocate(32, 8);
  auto* fallback = static_cast<std::byte*>(pool.allocate(8192, 128));
  *small = *fallback = std::byte{9};
  pool.deallocate(medium, 32, 8);
  const auto before = pool.statistics();
  CHECK(pool.trim() == 1);
  CHECK(pool.statistics().reserved_bytes == before.reserved_bytes - 64);
  CHECK(pool.statistics().pooled_requested_bytes_in_use == 16);
  CHECK(pool.trim() == 0);
  CHECK(*small == std::byte{9});
  CHECK(*fallback == std::byte{9});
  pool.deallocate(small, 16, 8);
  CHECK(pool.trim() == 1);
  CHECK(pool.statistics().reserved_bytes == 0);
  CHECK(upstream.statistics().bytes_in_use == 8192);
  pool.deallocate(fallback, 8192, 128);
  CHECK(upstream.statistics().bytes_in_use == 0);
}

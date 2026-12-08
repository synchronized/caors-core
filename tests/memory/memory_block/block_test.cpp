// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：memory_block_memory_memory_block_moves_ownership_test.cpp

#include "caors/memory/memory_block.h"
#include "memory_block_test_support.h"

using namespace caors::tests::memory_block;
TEST_CASE("memory - memory block moves ownership", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());
  caors::memory::memory_block block = caors::memory::allocate_block(64, 16, &tracking);
  void* ptr = block.data();

  caors::memory::memory_block moved = std::move(block);

  CHECK_FALSE(block);
  CHECK(moved);
  CHECK(moved.data() == ptr);
  CHECK(moved.resource() == &tracking);

  moved.reset();

  CHECK_FALSE(moved);
  CHECK(tracking.statistics().allocation_count == 1);
  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：memory_block_memory_memory_block_release_transfers_manual_ownership_test.cpp

#include "memory_block_test_support.h"

using namespace caors::tests::memory_block;
TEST_CASE("memory - memory block release transfers manual ownership", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());
  caors::memory::memory_block block = caors::memory::allocate_block(80, 16, &tracking);
  const auto released = block.release();
  REQUIRE(released.data != nullptr);
  CHECK(released.size == 80);
  CHECK(released.alignment == 16);
  REQUIRE(released.resource == &tracking);
  CHECK_FALSE(block);
  CHECK(block.size() == 0);
  CHECK(block.resource() == nullptr);
  CHECK(block.release().data == nullptr);
  CHECK(tracking.statistics().deallocation_count == 0);
  released.resource->deallocate(released.data, released.size, released.alignment);

  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：memory_block_memory_memory_block_releases_with_selected_resource_test.cpp

#include "memory_block_test_support.h"

using namespace caors::tests::memory_block;
TEST_CASE("memory - memory block releases with selected resource", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());

  {
    caors::memory::memory_block block = caors::memory::allocate_block(96, 32, &tracking);

    REQUIRE(block);
    REQUIRE(block.data() != nullptr);
    CHECK(block.size() == 96);
    CHECK(block.alignment() == 32);
    CHECK(block.resource() == &tracking);
    CHECK(reinterpret_cast<std::uintptr_t>(block.data()) % 32 == 0);
    CHECK(tracking.statistics().allocation_count == 1);
    CHECK(tracking.statistics().bytes_in_use == 96);
  }

  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：memory_block_memory_memory_block_survives_default_resource_changes_test.cpp

#include "memory_block_test_support.h"

using namespace caors::tests::memory_block;
TEST_CASE("memory - move assignment releases each block through its owner", "[memory]") {
  caors::tracking_resource first(&caors::memory::default_resource());
  caors::tracking_resource second(&caors::memory::default_resource());
  caors::memory::memory_block block = caors::memory::allocate_block(40, 16, &second);
  block = caors::memory::allocate_block(80, 32, &first);
  CHECK(block.resource() == &first);
  CHECK(second.statistics().bytes_in_use == 0);
  block.reset();
  CHECK(first.statistics().allocation_count == 1);
  CHECK(first.statistics().deallocation_count == 1);
  CHECK(first.statistics().bytes_in_use == 0);
  CHECK(second.statistics().allocation_count == 1);
  CHECK(second.statistics().deallocation_count == 1);
}

// 原测试文件：memory_block_memory_try_allocate_block_returns_empty_on_failure_test.cpp

#include "memory_block_test_support.h"

using namespace caors::tests::memory_block;
#if CAORS_HAS_EXCEPTIONS
TEST_CASE("memory - try allocate block returns empty on failure", "[memory]") {
  callback_memory_state state;
  caors::memory::callback_memory_resource resource(&test_failed_allocate, &test_deallocate, &state);

  caors::memory::memory_block block = caors::memory::try_allocate_block(48, 32, &resource);

  CHECK_FALSE(block);
  CHECK(block.data() == nullptr);
  CHECK(block.size() == 0);
  CHECK(block.resource() == nullptr);
  CHECK(state.allocate_count == 1);
  CHECK(state.deallocate_count == 0);
}
#endif

TEST_CASE("memory - zero byte allocation still transfers its release obligation", "[memory]") {
  caors::tracking_resource tracking;
  auto block = caors::memory::allocate_block(0, 32, &tracking);
  REQUIRE(block);
  const auto released = block.release();
  REQUIRE(released.data);
  REQUIRE(released.resource == &tracking);
  CHECK(released.size == 0);
  CHECK(released.alignment == 32);
  CHECK_FALSE(block);
  released.resource->deallocate(released.data, released.size, released.alignment);
  CHECK(tracking.statistics().deallocation_count == 1);
}

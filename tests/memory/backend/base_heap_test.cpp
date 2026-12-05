// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace {

struct alignas(128) heap_value {
  explicit heap_value(bool& destroyed, bool fail) : destroyed_(destroyed) {
    if (fail)
      throw std::runtime_error("构造失败");
  }
  ~heap_value() { destroyed_ = true; }
  bool& destroyed_;
};

TEST_CASE("Base 普通堆支持零长度、过对齐和空指针释放", "[memory]") {
  const auto tag = caors::base::register_memory_tag("caors.test.heap.raw");
  const auto before = caors::base::statistics(tag);
  for (std::size_t bytes : {0, 1, 129}) {
    void* ptr = caors::base::allocate(bytes, 256, tag);
    REQUIRE(ptr != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(ptr) % 256 == 0);
    CHECK(caors::base::statistics(tag).live_bytes == before.live_bytes + bytes);
    caors::base::deallocate(ptr);
  }
  caors::base::deallocate(nullptr);
  CHECK_THROWS_AS(caors::base::allocate(1, 3, tag), std::bad_alloc);
  CHECK_THROWS_AS(caors::base::allocate(std::numeric_limits<std::size_t>::max(), 8, tag),
                  std::bad_alloc);
  const auto after = caors::base::statistics(tag);
  CHECK(after.live_bytes == before.live_bytes);
  CHECK(after.allocation_count == before.allocation_count + 3);
  CHECK(after.deallocation_count == before.deallocation_count + 3);
}

TEST_CASE("Base 对象构造失败和正常析构均归还原标签存储", "[memory]") {
  const auto tag = caors::base::register_memory_tag("caors.test.heap.typed");
  const auto before = caors::base::statistics(tag);
  bool destroyed = false;
  REQUIRE_THROWS_AS(caors::base::create<heap_value>(tag, destroyed, true), std::runtime_error);
  CHECK_FALSE(destroyed);
  CHECK(caors::base::statistics(tag).live_bytes == before.live_bytes);
  const auto* object = caors::base::create<heap_value>(tag, destroyed, false);
  CHECK(reinterpret_cast<std::uintptr_t>(object) % alignof(heap_value) == 0);
  caors::base::destroy(object);
  caors::base::destroy<heap_value>(nullptr);
  CHECK(destroyed);
  const auto after = caors::base::statistics(tag);
  CHECK(after.allocation_count == before.allocation_count + 2);
  CHECK(after.deallocation_count == before.deallocation_count + 2);
  CHECK(after.live_bytes == before.live_bytes);
}

} // namespace

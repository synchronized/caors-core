// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/vector.h"
#include "caors/memory.h"
#include "caors/memory/memory_block.h"

#include <catch2/catch_all.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory_resource>
#include <new>
#include <string>
#include <vector>

static_assert(std::is_same_v<caors::memory::memory_resource, std::pmr::memory_resource>);

namespace {

class recording_pmr_resource final : public std::pmr::memory_resource {
public:
  explicit recording_pmr_resource(bool fail = false) noexcept : fail_(fail) {}

  std::size_t allocation_count = 0;
  std::size_t deallocation_count = 0;
  std::size_t last_size = 0;
  std::size_t last_alignment = 0;

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override {
    if (fail_) {
#if CAORS_HAS_EXCEPTIONS
      throw std::bad_alloc{};
#else
      std::abort();
#endif
    }

    ++allocation_count;
    last_size = size;
    last_alignment = alignment;
    return std::pmr::new_delete_resource()->allocate(size, alignment);
  }

  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) override {
    ++deallocation_count;
    last_size = size;
    last_alignment = alignment;
    std::pmr::new_delete_resource()->deallocate(ptr, size, alignment);
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }

  bool fail_ = false;
};

struct alignas(64) over_aligned_value {
  int value = 0;
};

} // namespace

TEST_CASE("memory - PMR resource routes standard containers through caors", "[memory][pmr]") {
  caors::tracking_resource tracking{&caors::memory::default_resource()};

  {
    std::pmr::vector<int> values{&tracking};
    values.push_back(1);
    values.push_back(2);

    std::pmr::string text{&tracking};
    text.assign(128, 'a');

    CHECK(values[1] == 2);
    CHECK(text.size() == 128);
    CHECK(tracking.statistics().allocation_count > 0);
  }

  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("memory - PMR resource preserves extended alignment", "[memory][pmr]") {
  caors::tracking_resource tracking{&caors::memory::default_resource()};

  std::pmr::polymorphic_allocator<over_aligned_value> allocator{&tracking};
  over_aligned_value* value = allocator.allocate(1);

  REQUIRE(value != nullptr);
  CHECK(reinterpret_cast<std::uintptr_t>(value) % alignof(over_aligned_value) == 0);

  allocator.deallocate(value, 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

TEST_CASE("memory - PMR resource equality follows the caors resource", "[memory][pmr]") {
  caors::tracking_resource first{&caors::memory::default_resource()};
  caors::tracking_resource second{&caors::memory::default_resource()};

  CHECK(first.is_equal(first));
  CHECK_FALSE(first.is_equal(second));
  CHECK_FALSE(first.is_equal(*std::pmr::new_delete_resource()));
}

TEST_CASE("memory - CAORS caller routes caors containers through pmr", "[memory][pmr]") {
  recording_pmr_resource resource;

  {
    caors::containers::vector<int> values{caors::memory::allocator<int>{&resource}};
    values.push_back(7);
    values.push_back(9);

    REQUIRE(values.size() == 2);
    CHECK(values[1] == 9);
    CHECK(resource.allocation_count > 0);
  }

  CHECK(resource.deallocation_count == resource.allocation_count);
}

TEST_CASE("memory - CAORS caller preserves size and alignment", "[memory][pmr]") {
  recording_pmr_resource resource;

  void* ptr = caors::allocate(sizeof(over_aligned_value), alignof(over_aligned_value), &resource);

  REQUIRE(ptr != nullptr);
  CHECK(resource.last_size == sizeof(over_aligned_value));
  CHECK(resource.last_alignment == alignof(over_aligned_value));

  caors::deallocate(ptr, sizeof(over_aligned_value), alignof(over_aligned_value), &resource);
  CHECK(resource.deallocation_count == 1);
}

TEST_CASE("memory - PMR allocation and release forward the same zero size", "[memory][pmr]") {
  recording_pmr_resource resource;

  void* ptr = caors::allocate(0, 64, &resource);

  REQUIRE(ptr != nullptr);
  CHECK(resource.last_size == 0);

  caors::deallocate(ptr, 0, 64, &resource);
  CHECK(resource.last_size == 0);
  CHECK(resource.deallocation_count == 1);
}

#if CAORS_HAS_EXCEPTIONS
TEST_CASE("memory - CAORS caller converts pmr allocation failure", "[memory][pmr]") {
  recording_pmr_resource resource{true};

  CHECK_FALSE(caors::memory::try_allocate_block(64, 16, &resource));
  CHECK_THROWS_AS(caors::allocate(64, 16, &resource), std::bad_alloc);
}
#endif

TEST_CASE("memory - CAORS allocator equality follows the standard resource", "[memory][pmr]") {
  recording_pmr_resource first;
  recording_pmr_resource second;

  caors::memory::allocator<int> values{&first};
  CHECK(values == caors::memory::allocator<char>{&first});
  CHECK(values != caors::memory::allocator<int>{&second});
  CHECK(values != caors::memory::allocator<int>{});
}

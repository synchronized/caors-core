// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <cstdlib>
#include <new>

namespace {

// 固定槽位避免观察工具自身分配；释放时同时核对原指针、大小和对齐。
class observed_resource final : public std::pmr::memory_resource {
public:
  std::size_t fail_at = 0;
  std::size_t payload_allocations = 0;
  std::size_t live = 0;

private:
  struct allocation {
    void* pointer{};
    std::size_t bytes{};
    std::size_t alignment{};
  };
  std::array<allocation, 16> slots_{};

  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (bytes >= 256 && ++payload_allocations == fail_at) {
      throw std::bad_alloc{};
    }
    for (auto& slot : slots_) {
      if (!slot.pointer) {
        slot = {std::pmr::new_delete_resource()->allocate(bytes, alignment), bytes, alignment};
        ++live;
        return slot.pointer;
      }
    }
    throw std::bad_alloc{};
  }

  void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override {
    for (auto& slot : slots_) {
      if (slot.pointer == pointer && slot.bytes == bytes && slot.alignment == alignment) {
        std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
        slot = {};
        --live;
        return;
      }
    }
    std::abort();
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};

} // namespace

TEST_CASE("P02 - host releases nested PMR allocations made in shared library") {
  observed_resource resource;
  {
    const auto rows = pmr_probe::make_rows(resource);
    REQUIRE(rows.size() == 1);
    CHECK(rows.get_allocator().resource() == &resource);
    CHECK(rows.front().first.get_allocator().resource() == &resource);
    CHECK(rows.front().second.get_allocator().resource() == &resource);
    CHECK(rows.front().first.size() == 256);
    CHECK(rows.front().second.size() == 512);
    REQUIRE(resource.live >= 3);
  }
  CHECK(resource.live == 0);
  const auto attempts = resource.payload_allocations;
  REQUIRE(attempts >= 2);
  for (std::size_t fail_at = 1; fail_at <= attempts; ++fail_at) {
    observed_resource failing;
    failing.fail_at = fail_at;
    REQUIRE_THROWS_AS(pmr_probe::make_rows(failing), std::bad_alloc);
    CHECK(failing.live == 0);
  }
}

TEST_CASE("P02 - move assignment retains the destination resource across the boundary") {
  observed_resource source_resource;
  observed_resource destination_resource;
  {
    auto source = pmr_probe::make_rows(source_resource);
    pmr_probe::rows destination{&destination_resource};
    destination = std::move(source);
    REQUIRE(destination.size() == 1);
    CHECK(destination.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().first.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().second.get_allocator().resource() == &destination_resource);
    CHECK(destination.front().first.size() == 256);
    CHECK(destination.front().second.size() == 512);
  }
  CHECK(source_resource.live == 0);
  CHECK(destination_resource.live == 0);
}

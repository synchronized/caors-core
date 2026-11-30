// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <cstdint>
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

// 两个 PMR 视图都把分配交给同一资源，因此能替对方释放。
class equivalent_view final : public std::pmr::memory_resource {
public:
  explicit equivalent_view(observed_resource& backend) : backend_(backend) {}

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override {
    return backend_.allocate(size, alignment);
  }
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) override {
    backend_.deallocate(ptr, size, alignment);
  }
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    auto* view = dynamic_cast<const equivalent_view*>(&other);
    return view && &view->backend_ == &backend_;
  }
  observed_resource& backend_;
};
} // namespace

TEST_CASE("P02 - equivalent resources exchange DLL buffers without exchanging allocators") {
  using namespace pmr_probe;
  observed_resource backend;
  equivalent_view first(backend);
  equivalent_view second(backend);
  {
    auto a = make_allocated_rows(allocator<entry>{first});
    allocated_rows b{allocator<entry>{second}};
    const auto* original = a.data();
    a.swap(b);
    CHECK(a.get_allocator().resource() == &first);
    CHECK(b.get_allocator().resource() == &second);
    CHECK(b.data() == original);
    REQUIRE(b.size() == 1);
    CHECK(b.front().first.get_allocator().resource() == &first);
  }
  CHECK(backend.live == 0);
}

TEST_CASE("P02 - candidate allocator respects object alignment and propagates payload failure") {
  struct alignas(128) aligned_value {
    std::byte value{};
  };
  observed_resource resource;
  {
    std::vector<aligned_value, pmr_probe::allocator<aligned_value>> values{
        pmr_probe::allocator<aligned_value>{resource}};
    values.resize(3);
    CHECK(reinterpret_cast<std::uintptr_t>(values.data()) % alignof(aligned_value) == 0);
  }
  CHECK(resource.live == 0);
  observed_resource failing;
  failing.fail_at = 2;
  REQUIRE_THROWS_AS(pmr_probe::make_allocated_rows(pmr_probe::allocator<pmr_probe::entry>{failing}),
                    std::bad_alloc);
  CHECK(failing.live == 0);
}

TEST_CASE("P02 - candidate allocator propagates into pairs and preserves assignment resources") {
  using namespace pmr_probe;
  using traits = std::allocator_traits<allocator<entry>>;
  static_assert(!traits::propagate_on_container_copy_assignment::value);
  static_assert(!traits::propagate_on_container_move_assignment::value);
  static_assert(!traits::propagate_on_container_swap::value);
  static_assert(!traits::is_always_equal::value);
  observed_resource a;
  observed_resource b;
  {
    const auto verify = [](const allocated_rows& list, std::pmr::memory_resource* resource) {
      REQUIRE(list.size() == 1);
      CHECK(list.get_allocator().resource() == resource);
      CHECK(list.front().first.get_allocator().resource() == resource);
      CHECK(list.front().second.get_allocator().resource() == resource);
      CHECK(list.front().first.size() == 256);
      CHECK(list.front().second.size() == 512);
    };
    auto original = make_allocated_rows(allocator<entry>{a});
    verify(original, &a);
    // 改变标准默认资源，验证隐式复制仍选择库固定资源。先恢复，再运行断言。
    struct restore_default {
      std::pmr::memory_resource* previous;
      ~restore_default() { std::pmr::set_default_resource(previous); }
    };
    auto copy = [&] {
      restore_default restore{std::pmr::set_default_resource(&b)};
      return allocated_rows(original);
    }();
    verify(copy, fixed_resource());
    allocated_rows specified(original, allocator<entry>{b});
    verify(specified, &b);
    auto moved = std::move(original);
    verify(moved, &a);
    specified = moved;
    verify(specified, &b);
    specified = std::move(moved);
    verify(specified, &b);
  }
  CHECK(a.live == 0);
  CHECK(b.live == 0);
}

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

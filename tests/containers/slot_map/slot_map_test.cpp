// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/slot_map.h"

#include <array>
#include <catch2/catch_all.hpp>
#include <optional>
#include <stdexcept>

namespace {
using int_map = caors::containers::slot_map<int>;
struct alignas(128) value {
  explicit value(int i) : id(i) {
    if (i < 0)
      throw std::invalid_argument("拒绝负数");
  }
  value(value&&) noexcept = default;
  value& operator=(value&&) noexcept = default;
  int id;
};
struct throwing_move {
  throwing_move(throwing_move&&) noexcept(false);
  throwing_move& operator=(throwing_move&&) noexcept(false);
};
template <class T>
concept accepted = requires { typename caors::containers::slot_map<T>; };
static_assert(!accepted<throwing_move>);
static_assert(!std::is_copy_constructible_v<int_map>);
static_assert(sizeof(int_map::handle) == 16);

class failing_resource final : public std::pmr::memory_resource {
public:
  int calls{}, fail_at{}, live{};

private:
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
    if (++calls == fail_at)
      throw std::bad_alloc{};
    auto* p = std::pmr::new_delete_resource()->allocate(bytes, alignment);
    ++live;
    return p;
  }
  void do_deallocate(void* p, std::size_t bytes, std::size_t alignment) override {
    --live;
    std::pmr::new_delete_resource()->deallocate(p, bytes, alignment);
  }
  bool do_is_equal(const caors::memory::memory_resource& other) const noexcept override {
    return this == &other;
  }
};
} // namespace

TEST_CASE("同槽位的跨表、同址重建和旧代句柄均失效", "[slot_map]") {
  int_map a, b;
  auto first = a.emplace(1), second = a.emplace(2), foreign = b.emplace(3);
  CHECK_FALSE(a.get({}));
  CHECK_FALSE(a.get(foreign));
  CHECK_FALSE(b.erase(first));
  REQUIRE(a.erase(first));
  CHECK(*std::as_const(a).get(second) == 2);
  auto reused = a.emplace(4);
  CHECK_FALSE(a.get(first));
  CHECK(reused != first);
  auto destination = std::move(a);
  CHECK(*destination.get(reused) == 4);
  CHECK_FALSE(a.get(reused));
  CHECK_FALSE(destination.get(a.emplace(5)));
  destination.clear();
  auto current = destination.emplace(6);
  CHECK_FALSE(destination.get(second));
  CHECK_FALSE(destination.get(reused));
  CHECK(*destination.get(current) == 6);
  std::optional<int_map> scene(std::in_place);
  auto old = scene->emplace(7);
  scene.emplace();
  scene->emplace(8);
  CHECK_FALSE(scene->get(old));
  auto generation = (std::numeric_limits<std::uint32_t>::max)() - 1;
  CHECK(caors::containers::detail::advance_slot_generation(generation));
  CHECK_FALSE(caors::containers::detail::advance_slot_generation(generation));
  CHECK(generation == (std::numeric_limits<std::uint32_t>::max)());
}

TEST_CASE("插入失败保持已有元素并允许复用空闲槽", "[slot_map]") {
  for (int allocation : {1, 2}) {
    failing_resource resource;
    {
      caors::containers::slot_map<value> map(&resource);
      resource.fail_at = resource.calls + allocation;
      REQUIRE_THROWS_AS(map.emplace(1), std::bad_alloc);
      REQUIRE(map.size() == 0);
      auto a = map.emplace(1), b = map.emplace(2);
      CHECK(reinterpret_cast<std::uintptr_t>(map.get(b)) % alignof(value) == 0);
      REQUIRE(map.erase(a));
      REQUIRE_THROWS_AS(map.emplace(-1), std::invalid_argument);
      REQUIRE(map.size() == 1);
      auto c = map.emplace(3);
      CHECK(map.get(b)->id == 2);
      CHECK(map.get(c)->id == 3);
      CHECK_FALSE(map.get(a));
    }
    CHECK(resource.live == 0);
  }
}

TEST_CASE("槽位元素构造使用调用方资源", "[slot_map]") {
  struct tracked_value {
    using allocator_type = caors::memory::allocator<int>;
    tracked_value(std::allocator_arg_t, allocator_type alloc, int id)
        : source(alloc.resource()), value(id) {}
    caors::memory::memory_resource* source;
    int value;
  };
  failing_resource resource;
  caors::containers::slot_map<tracked_value> map(&resource);
  auto handle = map.emplace(42);
  CHECK(map.get(handle)->source == &resource);
  CHECK(map.get(handle)->value == 42);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/pmr.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

#include <concepts>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <stdexcept>
#include <utility>

namespace {

// 原型保存完整对象的指针与析构函数；基类指针只供访问，不用于释放。
template <typename Base> class owner_probe {
public:
  template <std::derived_from<Base> Actual, typename... Args>
    requires std::is_nothrow_destructible_v<Actual>
  static owner_probe make(std::pmr::memory_resource& resource, Args&&... args) {
    std::pmr::polymorphic_allocator<> allocator{&resource};
    Actual* object = allocator.new_object<Actual>(std::forward<Args>(args)...);
    return owner_probe(object, static_cast<Base*>(object),
                       {&resource, [](std::pmr::memory_resource& source, void* address) noexcept {
                          std::pmr::polymorphic_allocator<>{&source}.delete_object(
                              static_cast<Actual*>(address));
                        }});
  }

  Base* get() const noexcept { return owned_ ? view_ : nullptr; }
  const void* complete_address() const noexcept { return owned_.get(); }

private:
  struct deleter {
    std::pmr::memory_resource* resource;
    void (*destroy)(std::pmr::memory_resource&, void*) noexcept;
    void operator()(void* address) const noexcept { destroy(*resource, address); }
  };

  owner_probe(void* object, Base* view, deleter destroy) noexcept
      : owned_(object, destroy), view_(view) {}

  std::unique_ptr<void, deleter> owned_;
  Base* view_;
};

struct first_base {
  int first = 17;
};
struct second_base {
  int second = 29;
};

struct alignas(128) immovable : first_base, second_base {
  explicit immovable(int& count) noexcept : destructions(count) {}
  immovable(immovable&&) = delete;
  ~immovable() { ++destructions; }
  int& destructions;
};

using owner = owner_probe<second_base>;
static_assert(!std::is_copy_constructible_v<owner>);
static_assert(std::is_nothrow_move_assignable_v<owner>);
static_assert(!std::has_virtual_destructor_v<second_base>);

TEST_CASE("P04 - moving ownership retains adjusted base view and destroys the complete object") {
  caors::tracking_resource tracking;
  caors::pmr_resource_view resource(tracking);
  int destructions = 0;
  {
    auto first = owner::make<immovable>(resource, destructions);
    auto* base = first.get();
    const void* complete = first.complete_address();
    REQUIRE(static_cast<const void*>(base) != complete);
    CHECK(reinterpret_cast<std::uintptr_t>(complete) % alignof(immovable) == 0);

    auto second = std::move(first);
    CHECK(first.get() == nullptr);
    CHECK(second.get() == base);
    auto third = owner::make<immovable>(resource, destructions);
    third = std::move(second);
    CHECK(second.get() == nullptr);
    REQUIRE(third.get() == base);
    CHECK(third.get()->second == 29);
    CHECK(third.complete_address() == complete);
    CHECK(destructions == 1);
  }
  CHECK(destructions == 2);
  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == 2);
  CHECK(tracking.statistics().deallocation_count == 2);
}

#if CAORS_HAS_EXCEPTIONS
struct throwing_object : second_base {
  throwing_object() { throw std::runtime_error("construction failed"); }
};

TEST_CASE("P04 - failed in-place construction releases the original allocation") {
  caors::tracking_resource tracking;
  caors::pmr_resource_view resource(tracking);
  REQUIRE_THROWS_AS(owner::make<throwing_object>(resource), std::runtime_error);
  CHECK(tracking.statistics().allocation_count == 1);
  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}
#endif

} // namespace

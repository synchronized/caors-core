// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/core/owned_object.h"
#include "caors/memory/heap/memory_tag.h"

#include <catch2/catch_all.hpp>

#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {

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

using owner = caors::core::owned_object<second_base>;
static_assert(!std::is_copy_constructible_v<owner>);
static_assert(std::is_nothrow_move_assignable_v<owner>);
static_assert(!std::has_virtual_destructor_v<second_base>);

TEST_CASE("P04 - moving ownership retains adjusted base view and destroys the complete object") {
  const auto before = caors::memory::statistics({});
  int destructions = 0;
  {
    auto first = caors::core::make_owned_as<second_base, immovable>(destructions);
    auto* base = first.get();
    const void* complete = static_cast<immovable*>(base);
    REQUIRE(static_cast<const void*>(base) != complete);
    CHECK(reinterpret_cast<std::uintptr_t>(complete) % alignof(immovable) == 0);

    auto second = std::move(first);
    CHECK(first.get() == nullptr);
    CHECK(second.get() == base);
    auto third = caors::core::make_owned_as<second_base, immovable>(destructions);
    third = std::move(second);
    CHECK(second.get() == nullptr);
    REQUIRE(third.get() == base);
    CHECK(third.get()->second == 29);
    CHECK(static_cast<immovable*>(third.get()) == complete);
    CHECK(destructions == 1);
  }
  CHECK(destructions == 2);
  CHECK(caors::memory::statistics({}).live_bytes == before.live_bytes);
}

#if CAORS_HAS_EXCEPTIONS
struct throwing_object : second_base {
  throwing_object() { throw std::runtime_error("construction failed"); }
};

TEST_CASE("P04 - failed in-place construction releases the original allocation") {
  const auto before = caors::memory::statistics({});
  REQUIRE_THROWS_AS(caors::core::make_owned<throwing_object>(), std::runtime_error);
  CHECK(caors::memory::statistics({}).deallocation_count == before.deallocation_count + 1);
  CHECK(caors::memory::statistics({}).live_bytes == before.live_bytes);
}
#endif

} // namespace

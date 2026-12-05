// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/resource_budget.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <barrier>
#include <limits>
#include <thread>
#include <type_traits>

namespace {
using caors::core::resource_budget;
using reservation = resource_budget::reservation;

static_assert(!std::is_copy_constructible_v<reservation>);
static_assert(!std::is_copy_assignable_v<reservation>);
static_assert(std::is_nothrow_move_constructible_v<reservation>);
static_assert(std::is_nothrow_move_assignable_v<reservation>);

TEST_CASE("core - budget checks remaining bytes without overflow", "[core][resource_budget]") {
  constexpr auto maximum = (std::numeric_limits<std::size_t>::max)();
  resource_budget budget{maximum};
  CHECK(budget.limit() == maximum);
  auto first = budget.try_reserve(maximum - 1);
  REQUIRE(first);
  CHECK_FALSE(budget.try_reserve(2));
  CHECK(budget.used() == maximum - 1);
  {
    auto last = budget.try_reserve(1);
    REQUIRE(last);
    CHECK(budget.used() == maximum);
    CHECK_FALSE(budget.try_reserve(1));
  }
  CHECK(budget.used() == maximum - 1);

  resource_budget empty{0};
  auto zero = empty.try_reserve(0);
  REQUIRE(zero);
  CHECK(zero.size() == 0);
  CHECK(empty.used() == 0);
  CHECK_FALSE(empty.try_reserve(1));
}

TEST_CASE("core - moving a reservation transfers its charge", "[core][resource_budget]") {
  resource_budget source{8};
  resource_budget destination{3};
  {
    auto original = source.try_reserve(8);
    reservation moved{std::move(original)};
    CHECK_FALSE(original);
    CHECK(original.size() == 0);
    auto target = destination.try_reserve(3);
    REQUIRE(target);
    target = std::move(moved);
    CHECK_FALSE(moved);
    REQUIRE(target);
    CHECK(target.size() == 8);
    CHECK(destination.used() == 0);
    CHECK(source.used() == 8);
  }
  CHECK(source.used() == 0);
  CHECK(source.try_reserve(8));
}

TEST_CASE("core - reservation can outlive its budget", "[core][resource_budget]") {
  auto charge = [] {
    resource_budget budget{32};
    return budget.try_reserve(32);
  }();
  REQUIRE(charge);
  CHECK(charge.size() == 32);
  charge = {};
  CHECK_FALSE(charge);
}

TEST_CASE("core - concurrent reservations share one limit", "[core][resource_budget]") {
  constexpr std::size_t workers = 8;
  resource_budget budget{3};
  std::array<reservation, workers> held;
  std::barrier start{static_cast<std::ptrdiff_t>(workers)};
  {
    std::array<std::jthread, workers> threads;
    for (std::size_t i = 0; i < workers; ++i) {
      threads[i] = std::jthread([&, i] {
        start.arrive_and_wait();
        held[i] = budget.try_reserve(1);
      });
    }
  }
  std::size_t accepted = 0;
  for (const auto& charge : held)
    accepted += charge.size();
  CHECK(accepted == 3);
  CHECK(budget.used() == accepted);
  CHECK_FALSE(budget.try_reserve(1));
  held = {};
  CHECK(budget.used() == 0);
  CHECK(budget.try_reserve(3));
}
} // namespace

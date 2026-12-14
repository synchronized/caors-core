// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_budget.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <barrier>
#include <limits>
#include <optional>
#include <thread>
#include <type_traits>

namespace {
using caors::memory_budget;
using reservation = memory_budget::reservation;

static_assert(!std::is_copy_constructible_v<reservation>);
static_assert(!std::is_copy_assignable_v<reservation>);
static_assert(std::is_nothrow_move_constructible_v<reservation>);
static_assert(std::is_nothrow_move_assignable_v<reservation>);

TEST_CASE("降额保留凭证，超额时可用量饱和为零，增额后可以再次申请", "[memory][memory_budget]") {
  constexpr auto maximum = (std::numeric_limits<std::size_t>::max)();
  memory_budget budget{maximum};
  auto held = budget.try_reserve(maximum);
  REQUIRE(held);
  budget.set_limit(0);
  const auto reduced = budget.snapshot();
  CHECK(reduced.limit == 0);
  CHECK(reduced.used == maximum);
  CHECK(reduced.available == 0);
  CHECK(reduced.overcommitted);
  CHECK_FALSE(budget.try_reserve(1));
  CHECK(budget.try_reserve(0));
  CHECK(held.size() == maximum);
  budget.set_limit(maximum);
  CHECK_FALSE(budget.snapshot().overcommitted);
  CHECK(budget.snapshot().available == 0);
  held = {};
  CHECK(budget.snapshot().available == maximum);
  CHECK(budget.try_reserve(maximum));
}

// 调用方逐项申请。失败返回时，局部凭证先析构，不能持有部分额度等待下一次重试。
using charges = std::array<reservation, 3>;
std::optional<charges> try_all(std::array<memory_budget*, 3> budgets,
                               std::array<std::size_t, 3> sizes) {
  charges held;
  for (std::size_t i = 0; i < budgets.size(); ++i) {
    held[i] = budgets[i]->try_reserve(sizes[i]);
    if (!held[i])
      return std::nullopt;
  }
  return held;
}

TEST_CASE("多预算逐项拒绝仅归还本轮取得的额度", "[memory][memory_budget]") {
  memory_budget a{8}, b{8}, c{8};
  auto existing = a.try_reserve(2);
  REQUIRE(existing);
  const std::array budgets{&a, &b, &c};
  for (auto* blocked : budgets) {
    blocked->set_limit(0);
    CHECK_FALSE(try_all(budgets, {6, 8, 8}));
    CHECK(a.used() == 2);
    CHECK(b.used() == 0);
    CHECK(c.used() == 0);
    blocked->set_limit(8);
  }
  auto accepted = try_all(budgets, {6, 0, 8});
  REQUIRE(accepted);
  CHECK((*accepted)[1]);
  CHECK(a.used() == 8);
  CHECK(b.used() == 0);
  CHECK(c.used() == 8);
  accepted.reset();
  CHECK(a.used() == 2);
  CHECK(c.used() == 0);
}

TEST_CASE("反向申请多个预算失败后不会互相占住额度", "[memory][memory_budget]") {
  memory_budget a{1}, b{1}, blocked{0};
  std::barrier start{2};
  const auto attempt = [&](memory_budget& first, memory_budget& second) {
    start.arrive_and_wait();
    for (int i = 0; i < 256; ++i)
      if (try_all({&first, &second, &blocked}, {1, 1, 1}))
        return false;
    return true;
  };
  bool other_ok{};
  std::jthread other{[&] { other_ok = attempt(b, a); }};
  const auto ok = attempt(a, b);
  other.join();
  CHECK(ok);
  CHECK(other_ok);
  CHECK(a.used() == 0);
  CHECK(b.used() == 0);
  blocked.set_limit(1);
  CHECK(try_all({&a, &b, &blocked}, {1, 1, 1}));
}

TEST_CASE("降额与申请竞争时快照一致，降额完成后不再接纳正额度", "[memory][memory_budget]") {
  memory_budget budget{2};
  auto base = budget.try_reserve(1);
  REQUIRE(base);
  std::barrier phase{2};
  constexpr int rounds = 256;
  bool valid = true;
  std::jthread worker{[&] {
    for (int i = 0; i < rounds; ++i) {
      phase.arrive_and_wait();
      budget.set_limit(0);
      phase.arrive_and_wait();
    }
  }};
  for (int i = 0; i < rounds; ++i) {
    budget.set_limit(2);
    phase.arrive_and_wait();
    auto racing = budget.try_reserve(1);
    const auto during = budget.snapshot();
    const auto expected = 1 + racing.size();
    valid &= during.used == expected && (during.limit == 0 || during.limit == 2) &&
             during.overcommitted == (during.limit == 0) &&
             during.available == (during.limit == 0 ? 0 : 2 - expected);
    phase.arrive_and_wait();
    const auto after = budget.snapshot();
    valid &= after.limit == 0 && after.used == expected && after.available == 0 &&
             after.overcommitted && !budget.try_reserve(1);
  }
  worker.join();
  CHECK(valid);
  CHECK(budget.used() == 1);
  base = {};
  CHECK_FALSE(budget.snapshot().overcommitted);
}

TEST_CASE("memory - budget checks remaining bytes without overflow", "[memory][memory_budget]") {
  constexpr auto maximum = (std::numeric_limits<std::size_t>::max)();
  memory_budget budget{maximum};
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

  memory_budget empty{0};
  auto zero = empty.try_reserve(0);
  REQUIRE(zero);
  CHECK(zero.size() == 0);
  CHECK(empty.used() == 0);
  CHECK_FALSE(empty.try_reserve(1));
}

TEST_CASE("memory - moving a reservation transfers its charge", "[memory][memory_budget]") {
  memory_budget source{8};
  memory_budget destination{3};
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

TEST_CASE("memory - reservation can outlive its budget", "[memory][memory_budget]") {
  auto charge = [] {
    memory_budget budget{32};
    return budget.try_reserve(32);
  }();
  REQUIRE(charge);
  CHECK(charge.size() == 32);
  charge = {};
  CHECK_FALSE(charge);
}

TEST_CASE("memory - concurrent reservations share one limit", "[memory][memory_budget]") {
  constexpr std::size_t workers = 8;
  memory_budget budget{3};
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

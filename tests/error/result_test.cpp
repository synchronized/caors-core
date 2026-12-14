// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/error.h"
#include "caors/base/result.h"

#include <catch2/catch_all.hpp>

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

TEST_CASE("result - carries value or error status", "[error]") {
  caors::result<int> ok = caors::ok(42);
  CHECK(ok);
  CHECK(ok.ok());
  CHECK_FALSE(ok.failed());
  CHECK(ok.has_value());
  CHECK(*ok == 42);
  CHECK(ok.value_or(7) == 42);

  caors::result<int> failed = caors::fail<int>(caors::error{caors::errc::invalid_argument});
  CHECK_FALSE(failed);
  CHECK_FALSE(failed.ok());
  CHECK(failed.failed());
  CHECK_FALSE(failed.has_value());
  CHECK(failed.error().failed());
  CHECK(failed.error().code().category() == caors::error_category());
  CHECK(failed.error() == caors::errc::invalid_argument);
  CHECK(failed.value_or(7) == 7);
}

TEST_CASE("result - provides pointer-like value access", "[error]") {
  caors::result<std::string> ok = caors::ok(std::string{"caors"});

  CHECK(ok->size() == 5);
  CHECK((*ok) == "caors");

  std::string moved = *std::move(ok);
  CHECK(moved == "caors");
}

TEST_CASE("result - value_or moves only the selected pointer", "[error]") {
  auto value = caors::ok(std::make_unique<int>(42));
  auto fallback = std::make_unique<int>(7);
  const int* original = value->get();
  const int* alternative = fallback.get();

  const auto selected = std::move(value).value_or(std::move(fallback));
  CHECK(selected.get() == original);
  CHECK(fallback.get() == alternative);

  auto failed = caors::fail<std::unique_ptr<int>>(caors::error{caors::errc::invalid_argument});
  const auto recovered = std::move(failed).value_or(std::move(fallback));
  CHECK(recovered.get() == alternative);
  CHECK_FALSE(fallback);
}

TEST_CASE("result - supports void result helpers", "[error]") {
  caors::result<void> ok = caors::ok();
  CHECK(ok);
  CHECK(ok.has_value());

  caors::result<void> failed = caors::fail(caors::error{caors::errc::unsupported});
  CHECK_FALSE(failed);
  CHECK_FALSE(failed.has_value());
  CHECK(failed.error().failed());
  CHECK(failed.error().code().category() == caors::error_category());
  CHECK(failed.error() == caors::errc::unsupported);
}

namespace {

enum class parse_error { missing, malformed };

constexpr bool check_branches() {
  caors::result<int, int> item = 0;
  if (!item || item.value() != 0)
    return false;
  item = caors::unexpected{0};
  if (item || item.error() != 0)
    return false;
  item = 17;
  caors::result<void, parse_error> done{};
  done.value();
  done = caors::unexpected{parse_error::missing};
  return item.value() == 17 && done.failed() && done.error() == parse_error::missing;
}
static_assert(check_branches());

struct counted_value {
  explicit counted_value(int& live) : live_(live) { ++live_; }
  counted_value(const counted_value&) = delete;
  ~counted_value() { --live_; }
  int& live_;
};

struct fragile_value {
  explicit fragile_value(int v) : value(v) {}
  fragile_value(const fragile_value& other) : value(other.value) {
    if (value < 0)
      throw std::runtime_error("复制失败");
  }
  fragile_value(fragile_value&&) { throw std::runtime_error("移动失败"); }
  fragile_value& operator=(const fragile_value&) = default;
  fragile_value& operator=(fragile_value&&) = default;
  int value;
};

struct copy_only {
  int value;
  explicit constexpr copy_only(int v) : value(v) {}
  copy_only(const copy_only&) = default;
  copy_only& operator=(const copy_only&) = default;
  copy_only(copy_only&&) = delete;
  copy_only& operator=(copy_only&&) = delete;
};

constexpr bool assign_copy_only() {
  using value_result = caors::result<copy_only, int>;
  value_result source{std::in_place, 42};
  value_result target{caors::unexpected{1}};
  target = std::move(source);
  if (!target || target->value != 42)
    return false;
  target->value = 0;
  target = std::move(source);
  if (target->value != 42)
    return false;

  const caors::unexpected<copy_only> error{copy_only{7}};
  caors::result<void, copy_only> failed{error}, done{};
  done = std::move(failed);
  return done.failed() && done.error().value == 7;
}
static_assert(assign_copy_only());
static_assert(!std::is_copy_assignable_v<caors::result<fragile_value, fragile_value>>);
static_assert(!std::is_move_assignable_v<caors::result<fragile_value, fragile_value>>);
static_assert(!std::is_move_assignable_v<caors::result<copy_only, std::unique_ptr<int>>>);

TEST_CASE("result - 构造错误分支抛异常时恢复成功值，随后仍可赋值", "[error]") {
  using parsed = caors::result<std::unique_ptr<int>, fragile_value>;
  parsed target{std::make_unique<int>(42)};
  const auto* address = target->get();
  const caors::unexpected<fragile_value> reason{fragile_value{7}};
  parsed source{reason};
  CHECK_THROWS_AS(target = std::move(source), std::runtime_error);
  REQUIRE(target.has_value());
  REQUIRE(target->get() == address);
  CHECK(**target == 42);
  CHECK(source.failed());
  target = parsed{std::make_unique<int>(9)};
  CHECK(**target == 9);
}

TEST_CASE("result - 失败分支无需构造值并支持独立错误类型", "[error]") {
  using parsed = caors::result<counted_value, parse_error>;
  static_assert(!std::is_default_constructible_v<parsed>);
  static_assert(!std::is_move_constructible_v<parsed>);
  int live = 0;
  {
    parsed failed = caors::unexpected{parse_error::malformed};
    CHECK(failed.error() == parse_error::malformed);
    CHECK_THROWS_AS(failed.value(), std::bad_variant_access);
    parsed success(std::in_place, live);
    CHECK(success);
    CHECK(live == 1);
  }
  CHECK(live == 0);

  caors::result<void, std::unique_ptr<int>> failed = caors::unexpected{std::make_unique<int>(8)};
  CHECK_THROWS_AS(failed.value(), std::bad_variant_access);
  const auto reason = std::move(failed).error();
  CHECK(*reason == 8);
}

TEST_CASE("result - 跨分支赋值抛出时保留旧分支", "[error]") {
  using parsed = caors::result<fragile_value, std::unique_ptr<int>>;
  parsed target = caors::unexpected{std::make_unique<int>(7)};
  auto* original = target.error().get();
  parsed source(std::in_place, 42);
  CHECK_THROWS_AS(target = std::move(source), std::runtime_error);
  REQUIRE(target.failed());
  CHECK(target.error().get() == original);

  caors::result<int, fragile_value> success = 11;
  const caors::unexpected<fragile_value> reason{fragile_value{42}};
  caors::result<int, fragile_value> failure = reason;
  failure.error().value = -1;
  CHECK_THROWS_AS(success = failure, std::runtime_error);
  CHECK(success.value() == 11);
}
} // namespace

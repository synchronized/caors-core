// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <bit>
#include <charconv>
#include <concepts>
#include <coroutine>
#include <ranges>
#include <source_location>
#include <span>
#include <stop_token>

static_assert(requires(std::stop_source source, std::stop_token token) {
  { source.get_token() } -> std::same_as<std::stop_token>;
  { token.stop_requested() } -> std::same_as<bool>;
  std::stop_callback{token, [] {}};
});
static_assert(requires(const char* begin, const char* end, float f, double d) {
  std::from_chars(begin, end, f);
  std::from_chars(begin, end, d);
});
static_assert(std::integral<int>);
static_assert(std::ranges::range<std::span<int>>);
#if !defined(__cpp_lib_ranges)
#error CAORS Meta requires C++20 ranges views (iota_view and transform_view)
#else
using indices = std::ranges::iota_view<unsigned, unsigned>;
using members = std::ranges::transform_view<indices, decltype([](unsigned i) { return i; })>;
static_assert(std::ranges::range<members>);
#endif
static_assert(std::source_location::current().line() > 0);
static_assert(sizeof(std::coroutine_handle<>) > 0);
static_assert(std::bit_cast<unsigned>(1) == 1);

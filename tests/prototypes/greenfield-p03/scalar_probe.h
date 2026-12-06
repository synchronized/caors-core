// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "domain.h"

#include <cstddef>
#include <typeindex>

namespace p03 {
enum class byte_code : std::uint8_t {};

// 前 13 项覆盖约定清单，其后检查原生整数别名及相同表示的独立类型。
template <class... T> struct scalar_samples {
  using result = std::array<id, sizeof...(T)>;
  static CAORS_LOCAL result query(domain& d) { return {d.query<const T&>()...}; }
  static auto types() { return std::array{std::type_index(typeid(T))...}; }
};
using samples =
    scalar_samples<bool, int, unsigned int, float, double, std::int8_t, std::uint8_t, std::int16_t,
                   std::uint16_t, std::int32_t, std::uint32_t, std::int64_t, std::uint64_t,
                   signed char, unsigned char, short, unsigned short, long, unsigned long,
                   long long, unsigned long long, char, std::byte, byte_code, int*>;
} // namespace p03

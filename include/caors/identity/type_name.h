// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/identity/type_declaration.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

namespace caors {

template <> struct type_declaration_traits<bool> {
  static constexpr type_declaration value{.name = "bool"};
};

template <> struct type_declaration_traits<char> {
  static constexpr type_declaration value{.name = "char"};
};

template <> struct type_declaration_traits<signed char> {
  static constexpr type_declaration value{.name = "signed_char"};
};

template <> struct type_declaration_traits<unsigned char> {
  static constexpr type_declaration value{.name = "unsigned_char"};
};

template <> struct type_declaration_traits<short> {
  static constexpr type_declaration value{.name = "short"};
};

template <> struct type_declaration_traits<unsigned short> {
  static constexpr type_declaration value{.name = "unsigned_short"};
};

template <> struct type_declaration_traits<int> {
  static constexpr type_declaration value{.name = "int"};
};

template <> struct type_declaration_traits<unsigned int> {
  static constexpr type_declaration value{.name = "unsigned_int"};
};

template <> struct type_declaration_traits<long> {
  static constexpr type_declaration value{.name = "long"};
};

template <> struct type_declaration_traits<unsigned long> {
  static constexpr type_declaration value{.name = "unsigned_long"};
};

template <> struct type_declaration_traits<long long> {
  static constexpr type_declaration value{.name = "long_long"};
};

template <> struct type_declaration_traits<unsigned long long> {
  static constexpr type_declaration value{.name = "unsigned_long_long"};
};

template <> struct type_declaration_traits<float> {
  static constexpr type_declaration value{.name = "float"};
};

template <> struct type_declaration_traits<double> {
  static constexpr type_declaration value{.name = "double"};
};

template <> struct type_declaration_traits<long double> {
  static constexpr type_declaration value{.name = "long_double"};
};

template <> struct type_declaration_traits<std::string> {
  static constexpr type_declaration value{.name = "std.string"};
};

template <> struct type_declaration_traits<caors::string> {
  static constexpr type_declaration value{.name = "caors.string"};
};

template <> struct type_declaration_traits<std::string_view> {
  static constexpr type_declaration value{.name = "std.string_view"};
};

template <> struct type_declaration_traits<std::filesystem::path> {
  static constexpr type_declaration value{.name = "std.filesystem.path"};
};

template <> struct type_declaration_traits<std::chrono::nanoseconds> {
  static constexpr type_declaration value{.name = "std.chrono.nanoseconds"};
};

template <> struct type_declaration_traits<std::chrono::microseconds> {
  static constexpr type_declaration value{.name = "std.chrono.microseconds"};
};

template <> struct type_declaration_traits<std::chrono::milliseconds> {
  static constexpr type_declaration value{.name = "std.chrono.milliseconds"};
};

template <> struct type_declaration_traits<std::chrono::seconds> {
  static constexpr type_declaration value{.name = "std.chrono.seconds"};
};

template <> struct type_declaration_traits<std::chrono::minutes> {
  static constexpr type_declaration value{.name = "std.chrono.minutes"};
};

template <> struct type_declaration_traits<std::chrono::hours> {
  static constexpr type_declaration value{.name = "std.chrono.hours"};
};

template <> struct type_declaration_traits<std::chrono::system_clock::time_point> {
  static constexpr type_declaration value{.name = "std.chrono.system_clock.time_point"};
};

template <> struct type_declaration_traits<caors::guid> {
  static constexpr type_declaration value{.name = "caors.guid"};
};

} // namespace caors

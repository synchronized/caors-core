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

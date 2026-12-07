// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/guid/guid.h"
#include "caors/containers/string.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <type_traits>

namespace caors::identity {

/** @brief 原生类型的声明名称。可特化 value，名称文本须在程序运行期间有效。 */
template <typename T> struct type_name_traits {
  static constexpr std::string_view value{};
};

template <> struct type_name_traits<bool> {
  static constexpr std::string_view value = "bool";
};

template <> struct type_name_traits<char> {
  static constexpr std::string_view value = "char";
};

template <> struct type_name_traits<signed char> {
  static constexpr std::string_view value = "signed_char";
};

template <> struct type_name_traits<unsigned char> {
  static constexpr std::string_view value = "unsigned_char";
};

template <> struct type_name_traits<short> {
  static constexpr std::string_view value = "short";
};

template <> struct type_name_traits<unsigned short> {
  static constexpr std::string_view value = "unsigned_short";
};

template <> struct type_name_traits<int> {
  static constexpr std::string_view value = "int";
};

template <> struct type_name_traits<unsigned int> {
  static constexpr std::string_view value = "unsigned_int";
};

template <> struct type_name_traits<long> {
  static constexpr std::string_view value = "long";
};

template <> struct type_name_traits<unsigned long> {
  static constexpr std::string_view value = "unsigned_long";
};

template <> struct type_name_traits<long long> {
  static constexpr std::string_view value = "long_long";
};

template <> struct type_name_traits<unsigned long long> {
  static constexpr std::string_view value = "unsigned_long_long";
};

template <> struct type_name_traits<float> {
  static constexpr std::string_view value = "float";
};

template <> struct type_name_traits<double> {
  static constexpr std::string_view value = "double";
};

template <> struct type_name_traits<long double> {
  static constexpr std::string_view value = "long_double";
};

template <> struct type_name_traits<std::string> {
  static constexpr std::string_view value = "std.string";
};

template <> struct type_name_traits<containers::string> {
  static constexpr std::string_view value = "caors.string";
};

template <> struct type_name_traits<std::string_view> {
  static constexpr std::string_view value = "std.string_view";
};

template <> struct type_name_traits<std::filesystem::path> {
  static constexpr std::string_view value = "std.filesystem.path";
};

template <> struct type_name_traits<std::chrono::nanoseconds> {
  static constexpr std::string_view value = "std.chrono.nanoseconds";
};

template <> struct type_name_traits<std::chrono::microseconds> {
  static constexpr std::string_view value = "std.chrono.microseconds";
};

template <> struct type_name_traits<std::chrono::milliseconds> {
  static constexpr std::string_view value = "std.chrono.milliseconds";
};

template <> struct type_name_traits<std::chrono::seconds> {
  static constexpr std::string_view value = "std.chrono.seconds";
};

template <> struct type_name_traits<std::chrono::minutes> {
  static constexpr std::string_view value = "std.chrono.minutes";
};

template <> struct type_name_traits<std::chrono::hours> {
  static constexpr std::string_view value = "std.chrono.hours";
};

template <> struct type_name_traits<std::chrono::system_clock::time_point> {
  static constexpr std::string_view value = "std.chrono.system_clock.time_point";
};

template <> struct type_name_traits<identity::guid> {
  static constexpr std::string_view value = "caors.guid";
};

/** @brief 读取忽略顶层 cv/ref 的声明名称。未声明时返回空视图。 */
template <typename T> [[nodiscard]] constexpr std::string_view declared_type_name() noexcept {
  return type_name_traits<std::remove_cvref_t<T>>::value;
}

} // namespace caors::identity

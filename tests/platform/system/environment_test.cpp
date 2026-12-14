// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/detection.h"
#include "caors/platform/environment.h"

#include <catch2/catch_all.hpp>
#include <cstdlib>
#include <string>

#if CAORS_PLATFORM_WINDOWS
#include <windows.h>
#endif

namespace {
using caors::platform::read_environment;

TEST_CASE("环境名称拒绝空名、等号、内嵌零及非法编码", "[platform.environment]") {
  for (auto name : {std::string_view{}, std::string_view{"a=b"}, std::string_view{"a\0b", 3}}) {
    auto value = read_environment(name);
    REQUIRE_FALSE(value);
    CHECK(value.error() == std::errc::invalid_argument);
  }
  for (auto name : {"\xc0\x80", "\xed\xa0\x80", "\xf0\x9f"}) {
    auto value = read_environment(name);
    REQUIRE_FALSE(value);
    CHECK(value.error() == std::errc::illegal_byte_sequence);
  }
}

#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_POSIX || CAORS_PLATFORM_WEB
constexpr char key[] = "CAORS_TEST_环境_6B8712";
#if CAORS_PLATFORM_WINDOWS
constexpr wchar_t wide_key[] = L"CAORS_TEST_环境_6B8712";
#endif
struct cleanup {
  ~cleanup() {
#if CAORS_PLATFORM_WINDOWS
    SetEnvironmentVariableW(wide_key, nullptr);
#else
    unsetenv(key);
#endif
  }
};

TEST_CASE("进程环境区分缺失和空值，读取长值后持有独立副本", "[platform.environment]") {
  const auto missing = read_environment(key);
  REQUIRE(missing);
  REQUIRE_FALSE(*missing);
  cleanup guard;
#if CAORS_PLATFORM_WINDOWS
  REQUIRE(SetEnvironmentVariableW(wide_key, L"") != 0);
  SetLastError(ERROR_ENVVAR_NOT_FOUND);
#else
  REQUIRE(setenv(key, "", 1) == 0);
#endif
  auto empty = read_environment(key);
  REQUIRE(empty);
  REQUIRE(empty->has_value());
  CHECK((*empty)->empty());

  auto expected = std::string(512, 'a') + "路径\U0001F600";
#if CAORS_PLATFORM_WINDOWS
  auto wide = std::wstring(512, L'a') + L"路径\U0001F600";
  REQUIRE(SetEnvironmentVariableW(wide_key, wide.c_str()) != 0);
#else
  REQUIRE(setenv(key, expected.c_str(), 1) == 0);
#endif
  auto extended = std::string{key} + "_suffix";
  auto value = read_environment(std::string_view{extended}.substr(0, sizeof(key) - 1));
  REQUIRE(value);
  REQUIRE(value->has_value());
#if CAORS_PLATFORM_WINDOWS
  const wchar_t surrogate[] = {static_cast<wchar_t>(0xd800), 0};
  REQUIRE(SetEnvironmentVariableW(wide_key, surrogate) != 0);
#else
  REQUIRE(setenv(key, "\xff", 1) == 0);
#endif
  auto invalid = read_environment(key);
  REQUIRE_FALSE(invalid);
  CHECK(invalid.error() == std::errc::illegal_byte_sequence);
  CHECK(**value == expected);
}
#endif
} // namespace

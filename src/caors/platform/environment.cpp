// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/environment.h"

#include "../base/utf8.h"
#include "caors/platform/detection.h"

#include <cstdlib>
#include <limits>
#include <stdexcept>

#if CAORS_PLATFORM_WINDOWS
#include <windows.h>
#endif

namespace caors::platform {
namespace {
using value_type = std::optional<std::string>;
using read_result = result<value_type, std::error_code>;

#if CAORS_PLATFORM_WINDOWS
read_result read_native(std::string_view name) {
  if (name.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
    return unexpected{std::make_error_code(std::errc::value_too_large)};
  const auto length = static_cast<int>(name.size());
  std::wstring key(name.size(), L'\0');
  const int units =
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), length, key.data(), length);
  if (!units)
    return unexpected{std::make_error_code(std::errc::illegal_byte_sequence)};
  key.resize(static_cast<std::size_t>(units));

  // 空值也返回零，须排除上次系统调用遗留的错误。环境增长时根据新长度重试。
  std::wstring buffer(256, L'\0');
  for (;;) {
    SetLastError(ERROR_SUCCESS);
    const DWORD size =
        GetEnvironmentVariableW(key.c_str(), buffer.data(), static_cast<DWORD>(buffer.size()));
    if (!size) {
      const auto code = GetLastError();
      if (code == ERROR_ENVVAR_NOT_FOUND)
        return value_type{};
      if (code == ERROR_SUCCESS)
        return value_type{std::in_place};
      return unexpected{std::error_code{static_cast<int>(code), std::system_category()}};
    }
    if (size > static_cast<DWORD>((std::numeric_limits<int>::max)()))
      return unexpected{std::make_error_code(std::errc::value_too_large)};
    if (size >= buffer.size()) {
      buffer.resize(size);
      continue;
    }
    const auto count = static_cast<int>(size);
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, buffer.data(), count,
                                          nullptr, 0, nullptr, nullptr);
    if (!bytes)
      return unexpected{std::make_error_code(std::errc::illegal_byte_sequence)};
    std::string text(static_cast<std::size_t>(bytes), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, buffer.data(), count, text.data(),
                             bytes, nullptr, nullptr))
      return unexpected{std::make_error_code(std::errc::illegal_byte_sequence)};
    return value_type{std::move(text)};
  }
}
#elif CAORS_PLATFORM_POSIX || CAORS_PLATFORM_WEB
read_result read_native(std::string_view name) {
  const auto* raw = std::getenv(std::string{name}.c_str());
  if (!raw)
    return value_type{};
  if (!caors::detail::is_valid_utf8(raw))
    return unexpected{std::make_error_code(std::errc::illegal_byte_sequence)};
  return value_type{raw};
}
#else
read_result read_native(std::string_view) {
  return unexpected{std::make_error_code(std::errc::operation_not_supported)};
}
#endif
} // namespace

read_result read_environment(std::string_view name) {
  if (name.empty() || name.find('\0') != name.npos || name.find('=') != name.npos)
    return unexpected{std::make_error_code(std::errc::invalid_argument)};
  if (!caors::detail::is_valid_utf8(name))
    return unexpected{std::make_error_code(std::errc::illegal_byte_sequence)};
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    return read_native(name);
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{std::make_error_code(std::errc::not_enough_memory)};
  } catch (const std::length_error&) {
    return unexpected{std::make_error_code(std::errc::value_too_large)};
  }
#endif
}
} // namespace caors::platform

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "json_cursor.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string>
#include <variant>

namespace caors::serialization::detail {

using json_number = std::variant<std::int64_t, std::uint64_t, double>;

// 调用方已验证 JSON 数字语法。旧格式允许极小的浮点数舍入为零。
[[nodiscard]] inline result<json_number> decode_json_number(std::string_view text) {
  if (text.find_first_of(".eE") != std::string_view::npos) {
    const std::string terminated{text};
    char* end = nullptr;
    const double number = std::strtod(terminated.c_str(), &end);
    if (end != terminated.c_str() + terminated.size() || !std::isfinite(number))
      return unexpected{invalid_json()};
    return json_number{number};
  }
  auto integer = [&]<typename T>(T number) -> result<json_number> {
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
      return unexpected{invalid_json()};
    return json_number{number};
  };
  return text.starts_with('-') ? integer(std::int64_t{}) : integer(std::uint64_t{});
}

} // namespace caors::serialization::detail

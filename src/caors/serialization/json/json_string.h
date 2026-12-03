// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_JSON_STRING_H_
#define CAORS_SERIALIZATION_DETAIL_JSON_STRING_H_

#include <string_view>

namespace caors::serialization::detail {

// 接收器可在超出输出预算时提前结束，普通文本按连续区间写出。
template <typename Append> bool append_json_string(std::string_view value, Append append) {
  if (!append("\""))
    return false;
  constexpr char digits[] = "0123456789abcdef";
  std::size_t segment_begin = 0;
  for (std::size_t index = 0; index < value.size(); ++index) {
    const auto character = static_cast<unsigned char>(value[index]);
    std::string_view escaped{};
    char unicode_escape[6]{};

    switch (character) {
    case '"':
      escaped = "\\\"";
      break;
    case '\\':
      escaped = "\\\\";
      break;
    case '\b':
      escaped = "\\b";
      break;
    case '\f':
      escaped = "\\f";
      break;
    case '\n':
      escaped = "\\n";
      break;
    case '\r':
      escaped = "\\r";
      break;
    case '\t':
      escaped = "\\t";
      break;
    default:
      if (character < 0x20U) {
        unicode_escape[0] = '\\';
        unicode_escape[1] = 'u';
        unicode_escape[2] = '0';
        unicode_escape[3] = '0';
        unicode_escape[4] = digits[(character >> 4U) & 0x0FU];
        unicode_escape[5] = digits[character & 0x0FU];
        escaped = std::string_view{unicode_escape, sizeof(unicode_escape)};
      }
      break;
    }

    if (escaped.empty()) {
      continue;
    }

    if (!append(value.substr(segment_begin, index - segment_begin)) || !append(escaped))
      return false;
    segment_begin = index + 1;
  }
  return append(value.substr(segment_begin)) && append("\"");
}

} // namespace caors::serialization::detail

#endif

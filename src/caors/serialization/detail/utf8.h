// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_UTF8_H_
#define CAORS_SERIALIZATION_DETAIL_UTF8_H_

#include <cstddef>
#include <string_view>

namespace caors::serialization::detail {

[[nodiscard]] inline bool is_valid_utf8(std::string_view text) noexcept {
  std::size_t index = 0;
  while (index < text.size()) {
    const auto lead = static_cast<unsigned char>(text[index++]);
    if (lead < 0x80)
      continue;
    if (lead < 0xC2 || lead > 0xF4)
      return false;
    const std::size_t count = lead < 0xE0 ? 1 : (lead < 0xF0 ? 2 : 3);
    if (text.size() - index < count)
      return false;

    // 首个续字节还决定是否为超长编码、代理项或超出 Unicode 范围。
    const auto second = static_cast<unsigned char>(text[index]);
    if ((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0) ||
        (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second >= 0x90))
      return false;
    for (std::size_t i = 0; i < count; ++i) {
      if ((static_cast<unsigned char>(text[index++]) & 0xC0U) != 0x80U)
        return false;
    }
  }
  return true;
}

} // namespace caors::serialization::detail

#endif

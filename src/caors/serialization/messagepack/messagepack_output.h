// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "../../core/utf8.h"
#include "caors/core/byte_buffer.h"
#include "caors/serialization/error.h"
#include <limits>
namespace caors::serialization::detail::mp {
inline void append_byte(core::byte_buffer& output, std::uint8_t value) {
  output.push_back(static_cast<std::byte>(value));
}

template <typename T> void append_big_endian(core::byte_buffer& output, T value) {
  static_assert(std::is_unsigned_v<T>);
  for (std::size_t shift = sizeof(T); shift != 0; --shift) {
    append_byte(output, static_cast<std::uint8_t>(value >> ((shift - 1U) * 8U)));
  }
}

inline void append_unsigned(core::byte_buffer& output, std::uint64_t value) {
  if (value <= 0x7FU) {
    append_byte(output, static_cast<std::uint8_t>(value));
  } else if (value <= std::numeric_limits<std::uint8_t>::max()) {
    append_byte(output, 0xCCU);
    append_big_endian(output, static_cast<std::uint8_t>(value));
  } else if (value <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, 0xCDU);
    append_big_endian(output, static_cast<std::uint16_t>(value));
  } else if (value <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, 0xCEU);
    append_big_endian(output, static_cast<std::uint32_t>(value));
  } else {
    append_byte(output, 0xCFU);
    append_big_endian(output, value);
  }
}

inline void append_signed(core::byte_buffer& output, std::int64_t value) {
  if (value >= 0) {
    append_unsigned(output, static_cast<std::uint64_t>(value));
  } else if (value >= -32) {
    append_byte(output, static_cast<std::uint8_t>(value));
  } else if (value >= std::numeric_limits<std::int8_t>::min()) {
    append_byte(output, 0xD0U);
    append_big_endian(output, static_cast<std::uint8_t>(value));
  } else if (value >= std::numeric_limits<std::int16_t>::min()) {
    append_byte(output, 0xD1U);
    append_big_endian(output, static_cast<std::uint16_t>(value));
  } else if (value >= std::numeric_limits<std::int32_t>::min()) {
    append_byte(output, 0xD2U);
    append_big_endian(output, static_cast<std::uint32_t>(value));
  } else {
    append_byte(output, 0xD3U);
    append_big_endian(output, static_cast<std::uint64_t>(value));
  }
}

inline error append_size(core::byte_buffer& output, std::size_t size, std::uint8_t fixed_marker,
                         std::uint8_t marker16, std::uint8_t marker32) {
  if (size <= 15U) {
    append_byte(output, static_cast<std::uint8_t>(fixed_marker | size));
  } else if (size <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, marker16);
    append_big_endian(output, static_cast<std::uint16_t>(size));
  } else if (size <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, marker32);
    append_big_endian(output, static_cast<std::uint32_t>(size));
  } else {
    return errc::invalid_argument;
  }
  return {};
}

inline error append_string(core::byte_buffer& output, std::string_view value) {
  if (!caors::core::detail::is_valid_utf8(value))
    return errc::invalid_argument;
  if (value.size() <= 31U) {
    append_byte(output, static_cast<std::uint8_t>(0xA0U | value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint8_t>::max()) {
    append_byte(output, 0xD9U);
    append_big_endian(output, static_cast<std::uint8_t>(value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint16_t>::max()) {
    append_byte(output, 0xDAU);
    append_big_endian(output, static_cast<std::uint16_t>(value.size()));
  } else if (value.size() <= std::numeric_limits<std::uint32_t>::max()) {
    append_byte(output, 0xDBU);
    append_big_endian(output, static_cast<std::uint32_t>(value.size()));
  } else {
    return errc::invalid_argument;
  }

  const auto* begin = reinterpret_cast<const std::byte*>(value.data());
  output.append({begin, value.size()});
  return {};
}

} // namespace caors::serialization::detail::mp

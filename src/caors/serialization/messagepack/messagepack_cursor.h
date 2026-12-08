// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "../../core/utf8.h"
#include "caors/base/result.h"
#include "caors/identity/guid.h"
#include "caors/serialization/error.h"
#include <bit>
#include <variant>

namespace caors::serialization::detail::mp {
struct array_header {
  std::size_t count;
};
struct map_header {
  std::size_t count;
};
using token = std::variant<std::monostate, bool, std::uint64_t, std::int64_t, double,
                           std::string_view, array_header, map_header>;

using logical_token =
    std::variant<std::monostate, bool, std::uint64_t, std::int64_t, float, double, std::string_view,
                 std::span<const std::byte>, identity::guid, array_header, map_header>;

// 游标只解码一个标记及其直接载荷，字符串借用输入。两条读取路径共用边界检查和字节序。
template <bool Logical> class basic_cursor {
public:
  using token = std::conditional_t<Logical, logical_token, detail::mp::token>;
  explicit basic_cursor(std::span<const std::byte> bytes, std::size_t strings, std::size_t items)
      : bytes_(bytes), strings_(strings), items_(items) {}
  std::size_t remaining() const noexcept { return bytes_.size(); }
  bool empty() const noexcept { return bytes_.empty(); }
  result<token> next() {
    if (bytes_.empty())
      return unexpected{error{errc::invalid_argument}};
    const auto marker = std::to_integer<std::uint8_t>(bytes_.front());
    bytes_ = bytes_.subspan(1);
    if (marker <= 0x7f)
      return token{std::uint64_t{marker}};
    if (marker >= 0xe0)
      return token{static_cast<std::int64_t>(static_cast<std::int8_t>(marker))};
    if ((marker & 0xf0) == 0x80)
      return container(true, marker & 0xf);
    if ((marker & 0xf0) == 0x90)
      return container(false, marker & 0xf);
    if ((marker & 0xe0) == 0xa0)
      return string_value(marker & 0x1f);
    switch (marker) {
    case 0xc0:
      return token{};
    case 0xc2:
    case 0xc3:
      return token{marker == 0xc3};
    case 0xc4:
      return binary<std::uint8_t>();
    case 0xc5:
      return binary<std::uint16_t>();
    case 0xc6:
      return binary<std::uint32_t>();
    case 0xd8:
      if constexpr (Logical) {
        if (bytes_.size() < 17 || bytes_[0] != std::byte{1})
          return unexpected{error{errc::invalid_argument}};
        identity::guid::byte_array id;
        for (std::size_t i = 0; i < 16; ++i)
          id[i] = std::to_integer<std::uint8_t>(bytes_[i + 1]);
        bytes_ = bytes_.subspan(17);
        return token{identity::guid{id}};
      } else
        return unexpected{error{errc::unsupported}};
    case 0xc1:
      return unexpected{error{errc::invalid_argument}};
    case 0xca:
      return number<float, std::conditional_t<Logical, float, double>>();
    case 0xcb:
      return number<double, double>();
    case 0xcc:
      return number<std::uint8_t, std::uint64_t>();
    case 0xcd:
      return number<std::uint16_t, std::uint64_t>();
    case 0xce:
      return number<std::uint32_t, std::uint64_t>();
    case 0xcf:
      return number<std::uint64_t, std::uint64_t>();
    case 0xd0:
      return number<std::int8_t, std::int64_t>();
    case 0xd1:
      return number<std::int16_t, std::int64_t>();
    case 0xd2:
      return number<std::int32_t, std::int64_t>();
    case 0xd3:
      return number<std::int64_t, std::int64_t>();
    case 0xd9:
      return sized<std::uint8_t>(kind::string);
    case 0xda:
      return sized<std::uint16_t>(kind::string);
    case 0xdb:
      return sized<std::uint32_t>(kind::string);
    case 0xdc:
      return sized<std::uint16_t>(kind::array);
    case 0xdd:
      return sized<std::uint32_t>(kind::array);
    case 0xde:
      return sized<std::uint16_t>(kind::map);
    case 0xdf:
      return sized<std::uint32_t>(kind::map);
    default:
      return unexpected{error{errc::unsupported}};
    }
  }

private:
  enum class kind { string, array, map };

  template <typename T> result<T> word() {
    if (sizeof(T) > bytes_.size())
      return unexpected{error{errc::invalid_argument}};
    std::uint64_t bits{};
    for (auto byte : bytes_.first(sizeof(T)))
      bits = (bits << 8) | std::to_integer<std::uint8_t>(byte);
    bytes_ = bytes_.subspan(sizeof(T));
    // 先按大端合成等宽的无符号字，再解释补码或 IEEE 浮点位模式。
    if constexpr (std::is_floating_point_v<T>) {
      using word_type = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
      return std::bit_cast<T>(static_cast<word_type>(bits));
    } else {
      return std::bit_cast<T>(static_cast<std::make_unsigned_t<T>>(bits));
    }
  }
  template <typename Size> result<token> binary() {
    if constexpr (Logical) {
      auto n = word<Size>();
      if (!n || *n > bytes_.size())
        return unexpected{error{errc::invalid_argument}};
      auto data = bytes_.first(*n);
      bytes_ = bytes_.subspan(*n);
      return token{data};
    } else
      return unexpected{error{errc::unsupported}};
  }
  template <typename Stored, typename Native> result<token> number() {
    auto n = word<Stored>();
    if (!n)
      return unexpected{n.error()};
    return token{static_cast<Native>(*n)};
  }
  template <typename T> result<token> sized(kind k) {
    auto n = word<T>();
    if (!n)
      return unexpected{n.error()};
    return k == kind::string ? string_value(*n) : container(k == kind::map, *n);
  }
  result<token> string_value(std::size_t n) {
    if (n > strings_ || n > bytes_.size())
      return unexpected{error{errc::invalid_argument}};
    std::string_view text{reinterpret_cast<const char*>(bytes_.data()), n};
    if (!caors::core::detail::is_valid_utf8(text))
      return unexpected{error{errc::invalid_argument}};
    bytes_ = bytes_.subspan(n);
    return token{text};
  }
  result<token> container(bool map, std::size_t n) const {
    if (n > items_ || n > bytes_.size() / (map ? 2U : 1U))
      return unexpected{error{errc::invalid_argument}};
    return map ? token{map_header{n}} : token{array_header{n}};
  }
  std::span<const std::byte> bytes_;
  std::size_t strings_;
  std::size_t items_;
};

} // namespace caors::serialization::detail::mp

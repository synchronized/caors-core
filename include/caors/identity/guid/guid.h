// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/result.h"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace caors::identity {

/**
 * @brief 128-bit 全局唯一标识值类型。
 *
 * `guid` 保存标准 UUID/GUID 的 16 字节值，可用于类型、资源、资产和序列化对象等需要稳定
 * 标识的场景。默认构造得到 nil GUID。
 */
class CAORS_API guid {
public:
  using byte_array = std::array<std::uint8_t, 16>;

  static constexpr std::size_t text_size = 36;

  constexpr guid() noexcept = default;
  explicit constexpr guid(byte_array bytes) noexcept : bytes_(bytes) {}

  [[nodiscard]] static constexpr guid nil() noexcept { return guid{}; }
  [[nodiscard]] static constexpr guid from_bytes(byte_array bytes) noexcept { return guid{bytes}; }
  /** @brief 解析标准格式，接受大小写十六进制，格式错误时返回空。 */
  [[nodiscard]] static constexpr std::optional<guid> parse(std::string_view text) noexcept;
  /** @brief 在编译期解析标识，格式错误会导致编译失败。 */
  [[nodiscard]] static consteval guid literal(std::string_view text);
  /** @brief 使用系统随机源生成 UUIDv4，失败时保留平台取熵错误。 */
  [[nodiscard]] static result<guid, std::error_code> v4() noexcept;
  /** @brief 按命名空间和名称的原始字节生成 UUIDv5，名称可含零字节。 */
  [[nodiscard]] static guid v5(guid namespace_id, std::string_view name) noexcept;

  [[nodiscard]] constexpr const byte_array& bytes() const noexcept { return bytes_; }
  [[nodiscard]] constexpr bool is_nil() const noexcept { return bytes_ == byte_array{}; }
  [[nodiscard]] constexpr explicit operator bool() const noexcept { return !is_nil(); }
  /** @brief 写入 36 个小写标准格式字符，返回借用缓冲区的视图，末尾不写零。 */
  [[nodiscard]] std::string_view format_to(std::span<char, text_size> buffer) const noexcept;
  [[nodiscard]] std::string string() const;

  /** @brief 按标准字节顺序进行字典序比较。 */
  constexpr auto operator<=>(const guid&) const noexcept = default;

private:
  byte_array bytes_{};
};

constexpr std::optional<guid> guid::parse(std::string_view text) noexcept {
  if (text.size() != text_size) {
    return std::nullopt;
  }
  constexpr auto digit = [](char c) {
    if (c >= '0' && c <= '9') {
      return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
      return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
      return c - 'A' + 10;
    }
    return -1;
  };
  byte_array bytes{};
  std::size_t cursor = 0;
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    if ((i == 4 || i == 6 || i == 8 || i == 10) && text[cursor++] != '-') {
      return std::nullopt;
    }
    const auto high = digit(text[cursor++]);
    const auto low = digit(text[cursor++]);
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    bytes[i] = static_cast<std::uint8_t>((high << 4) | low);
  }
  return guid{bytes};
}

consteval guid guid::literal(std::string_view text) { return parse(text).value(); }

/** @brief `guid` 的哈希函数，供 unordered 容器使用。 */
struct CAORS_API guid_hash {
  [[nodiscard]] std::size_t operator()(const guid& value) const noexcept;
};

} // namespace caors::identity

namespace caors {

using identity::guid;
using identity::guid_hash;

} // namespace caors

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/guid.h"

#include <algorithm>
#include <bit>

#if defined(_WIN32)
#include <windows.h>

#include <bcrypt.h>
#else
#include <unistd.h>
#endif

namespace caors::base {
namespace {

constexpr guid with_version(guid::byte_array bytes, std::uint8_t version) noexcept {
  bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0fU) | (version << 4));
  bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3fU) | 0x80U);
  return guid{bytes};
}

// UUIDv5 使用 SHA-1 的前 128 位。消息、填充长度和摘要均按大端字节序处理。
using sha1_state = std::array<std::uint32_t, 5>;
using sha1_block = std::array<std::uint8_t, 64>;

constexpr void compress(sha1_state& state, const sha1_block& block) noexcept {
  std::array<std::uint32_t, 80> words{};
  for (std::size_t i = 0; i < 16; ++i) {
    for (std::size_t j = 0; j < 4; ++j) {
      words[i] = (words[i] << 8) | block[4 * i + j];
    }
  }
  for (std::size_t i = 16; i < words.size(); ++i) {
    words[i] = std::rotl(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
  }
  auto [a, b, c, d, e] = state;
  for (std::size_t i = 0; i < words.size(); ++i) {
    std::uint32_t f;
    std::uint32_t k;
    if (i < 20) {
      f = (b & c) | (~b & d);
      k = 0x5a827999U;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ed9eba1U;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8f1bbcdcU;
    } else {
      f = b ^ c ^ d;
      k = 0xca62c1d6U;
    }
    const auto next = std::rotl(a, 5) + f + e + k + words[i];
    e = d;
    d = c;
    c = std::rotl(b, 30);
    b = a;
    a = next;
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
}

constexpr guid name_uuid(guid namespace_id, std::string_view name) noexcept {
  sha1_state state{0x67452301U, 0xefcdab89U, 0x98badcfeU, 0x10325476U, 0xc3d2e1f0U};
  sha1_block block{};
  std::ranges::copy(namespace_id.bytes(), block.begin());
  std::size_t used = namespace_id.bytes().size();
  const auto append = [&](std::uint8_t byte) {
    block[used++] = byte;
    if (used == block.size()) {
      compress(state, block);
      used = 0;
    }
  };
  for (char byte : name) {
    append(static_cast<std::uint8_t>(byte));
  }
  const auto bits = (static_cast<std::uint64_t>(name.size()) + namespace_id.bytes().size()) * 8;
  append(0x80);
  while (used != 56) {
    append(0);
  }
  for (int shift = 56; shift >= 0; shift -= 8) {
    append(static_cast<std::uint8_t>(bits >> shift));
  }
  guid::byte_array bytes{};
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    bytes[i] = static_cast<std::uint8_t>(state[i / 4] >> (24 - 8 * (i % 4)));
  }
  return with_version(bytes, 5);
}

// RFC 9562 附录 A.3 和 A.4 提供的标准向量也覆盖目标编译器上的字节序。
static_assert(with_version(guid::literal("919108f7-52d1-3320-5bac-f847db4148a8").bytes(), 4) ==
              guid::literal("919108f7-52d1-4320-9bac-f847db4148a8"));
static_assert(name_uuid(guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8"), "www.example.com") ==
              guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2"));

} // namespace

std::optional<guid> guid::v4() noexcept {
  byte_array bytes{};
#if defined(_WIN32)
  if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                      BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
    return std::nullopt;
  }
#else
  if (getentropy(bytes.data(), bytes.size()) != 0) {
    return std::nullopt;
  }
#endif
  return with_version(bytes, 4);
}

guid guid::v5(guid namespace_id, std::string_view name) noexcept {
  return name_uuid(namespace_id, name);
}

std::string_view guid::format_to(std::span<char, text_size> buffer) const noexcept {
  constexpr std::string_view digits = "0123456789abcdef";
  std::size_t cursor = 0;
  for (std::size_t i = 0; i < bytes_.size(); ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10) {
      buffer[cursor++] = '-';
    }
    buffer[cursor++] = digits[bytes_[i] >> 4];
    buffer[cursor++] = digits[bytes_[i] & 0x0fU];
  }
  return {buffer.data(), buffer.size()};
}

std::string guid::string() const {
  std::array<char, text_size> buffer;
  return std::string{format_to(buffer)};
}

std::size_t guid_hash::operator()(const guid& value) const noexcept {
  std::uint64_t hash = 1469598103934665603ULL;
  for (const std::uint8_t byte : value.bytes()) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }

  // 先固定 64 位混合，再折叠到目标位宽，避免 wasm32 隐式截断。
  if constexpr (sizeof(std::size_t) < sizeof(std::uint64_t)) {
    return static_cast<std::size_t>(hash ^ (hash >> 32U));
  }
  return static_cast<std::size_t>(hash);
}

} // namespace caors::base

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/sha256.h"

#include <algorithm>
#include <bit>
#include <limits>

namespace caors::base {
namespace {

using state = std::array<std::uint32_t, 8>;
using block = std::array<std::byte, 64>;
constexpr state initial_state{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                              0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

// FIPS 180-4 第 4.2.2 节定义的 SHA-256 轮常量。
constexpr std::array<std::uint32_t, 64> constants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
    0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
    0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
    0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
    0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
    0xc67178f2U};

constexpr void compress(state& hash, std::span<const std::byte, 64> input) noexcept {
  std::array<std::uint32_t, 64> words{};
  for (std::size_t i = 0; i < 16; ++i) {
    for (std::size_t j = 0; j < 4; ++j) {
      words[i] = (words[i] << 8) | std::to_integer<std::uint32_t>(input[i * 4 + j]);
    }
  }
  for (std::size_t i = 16; i < words.size(); ++i) {
    const auto x = words[i - 15];
    const auto y = words[i - 2];
    const auto s0 = std::rotr(x, 7) ^ std::rotr(x, 18) ^ (x >> 3);
    const auto s1 = std::rotr(y, 17) ^ std::rotr(y, 19) ^ (y >> 10);
    words[i] = words[i - 16] + s0 + words[i - 7] + s1;
  }
  auto [a, b, c, d, e, f, g, h] = hash;
  for (std::size_t i = 0; i < words.size(); ++i) {
    const auto sum1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
    const auto sum0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
    const auto next = h + sum1 + ((e & f) ^ (~e & g)) + constants[i] + words[i];
    const auto majority = (a & b) ^ (a & c) ^ (b & c);
    h = g;
    g = f;
    f = e;
    e = d + next;
    d = c;
    c = b;
    b = a;
    a = next + sum0 + majority;
  }
  hash[0] += a;
  hash[1] += b;
  hash[2] += c;
  hash[3] += d;
  hash[4] += e;
  hash[5] += f;
  hash[6] += g;
  hash[7] += h;
}

constexpr sha256_digest finish(state hash, block tail, std::uint64_t byte_count) noexcept {
  const auto used = static_cast<std::size_t>(byte_count % tail.size());
  tail[used] = std::byte{0x80};
  std::ranges::fill(std::span{tail}.subspan(used + 1), std::byte{});
  // 长度字段固定占最后八个字节，当前块放不下时单独追加一块。
  if (used >= 56) {
    compress(hash, tail);
    tail.fill(std::byte{});
  }
  const auto bits = byte_count * 8;
  for (std::size_t i = 0; i < 8; ++i) {
    tail[63 - i] = static_cast<std::byte>((bits >> (i * 8)) & 0xffU);
  }
  compress(hash, tail);
  sha256_digest output{};
  for (std::size_t i = 0; i < output.size(); ++i) {
    output[i] = static_cast<std::byte>((hash[i / 4] >> (24 - 8 * (i % 4))) & 0xffU);
  }
  return output;
}

// 用标准消息 abc 在目标编译器上校验压缩、填充和输出字节序。
static_assert(finish(initial_state, {std::byte{'a'}, std::byte{'b'}, std::byte{'c'}}, 3) ==
              std::bit_cast<sha256_digest>(std::array<std::uint8_t, 32>{
                  0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                  0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                  0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad}));

} // namespace

sha256_hasher::sha256_hasher() noexcept : state_(initial_state) {}

error sha256_hasher::update(std::span<const std::byte> bytes) noexcept {
  constexpr auto max_bytes = std::numeric_limits<std::uint64_t>::max() / 8;
  if (bytes.size() > max_bytes - byte_count_) {
    return errc::invalid_argument;
  }
  if (bytes.empty()) {
    return {};
  }
  const auto used = static_cast<std::size_t>(byte_count_ % tail_.size());
  byte_count_ += bytes.size();
  if (used != 0) {
    const auto take = std::min(bytes.size(), tail_.size() - used);
    std::ranges::copy(bytes.first(take), tail_.begin() + used);
    if (used + take < tail_.size()) {
      return {};
    }
    compress(state_, tail_);
    bytes = bytes.subspan(take);
  }
  while (bytes.size() >= tail_.size()) {
    compress(state_, bytes.first<64>());
    bytes = bytes.subspan(tail_.size());
  }
  std::ranges::copy(bytes, tail_.begin());
  return {};
}

sha256_digest sha256_hasher::digest() const noexcept { return finish(state_, tail_, byte_count_); }

result<sha256_digest> sha256(std::span<const std::byte> bytes) noexcept {
  sha256_hasher hasher;
  if (auto status = hasher.update(bytes); status.failed()) {
    return unexpected{status};
  }
  return hasher.digest();
}

} // namespace caors::base

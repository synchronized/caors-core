// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/sha256.h"

#include <catch2/catch_all.hpp>

#include <string>
#include <string_view>

namespace {
std::string hex(const caors::base::sha256_digest& digest) {
  constexpr std::string_view digits = "0123456789abcdef";
  std::string text;
  for (auto byte : digest) {
    const auto value = std::to_integer<unsigned>(byte);
    text += digits[value >> 4];
    text += digits[value & 15];
  }
  return text;
}
} // namespace

TEST_CASE("base - SHA-256 matches known byte and padding boundary digests", "[base]") {
  std::array<std::byte, 256> input;
  for (std::size_t i = 0; i < input.size(); ++i) {
    input[i] = static_cast<std::byte>(i);
  }
  struct vector {
    std::size_t size;
    std::string_view expected;
  };
  constexpr vector cases[]{
      {0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
      {55, "463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59"},
      {56, "da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562"},
      {63, "29af2686fd53374a36b0846694cc342177e428d1647515f078784d69cdb9e488"},
      {64, "fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108"},
      {65, "4bfd2c8b6f1eec7a2afeb48b934ee4b2694182027e6d0fc075074f2fabb31781"},
      {256, "40aff2e9d2d8922e47afd4648e6967497158785fbd1da870e7110266bf944880"}};
  for (auto [size, expected] : cases) {
    CAPTURE(size);
    const auto bytes = std::span{input}.first(size);
    const auto one = caors::base::sha256(bytes);
    REQUIRE(one);
    REQUIRE(hex(*one) == expected);
    for (std::size_t split = 0; split <= size; ++split) {
      CAPTURE(split);
      caors::base::sha256_hasher start;
      REQUIRE(start.update(bytes.first(split)).succeeded());
      const auto prefix = start.digest();
      auto continued = start;
      REQUIRE(continued.update({}).succeeded());
      REQUIRE(continued.update(bytes.subspan(split)).succeeded());
      CHECK(continued.digest() == *one);
      CHECK(start.digest() == prefix);
    }
  }
}

TEST_CASE("base - SHA-256 hashes one million a bytes in chunks", "[base]") {
  caors::base::sha256_hasher hasher;
  std::array<std::byte, 1000> chunk;
  chunk.fill(std::byte{'a'});
  for (int i = 0; i < 1000; ++i) {
    REQUIRE(hasher.update(chunk).succeeded());
  }
  CHECK(hex(hasher.digest()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

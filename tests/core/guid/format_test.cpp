// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/type_guid.h"
#include "caors/base/guid.h"

#include <catch2/catch_all.hpp>

namespace {
constexpr auto dns = caors::guid::literal("6BA7B810-9DAD-11D1-80B4-00C04FD430C8");
static_assert(sizeof(caors::base::guid) == 16 && sizeof(caors::type_guid) == 16);
static_assert(!std::is_convertible_v<caors::guid, caors::type_guid>);
static_assert(caors::type_guid::nil() < caors::type_guid{dns});
static_assert(caors::guid::literal("00ffffff-ffff-ffff-ffff-ffffffffffff") <
              caors::guid::literal("01000000-0000-0000-0000-000000000000"));
static_assert(!caors::guid::parse("6ba7b810+9dad-11d1-80b4-00c04fd430c8"));
} // namespace

TEST_CASE("base - guid formats into the caller's buffer", "[core]") {
  std::array<char, caors::guid::text_size + 1> buffer{};
  buffer.back() = '!';
  const auto text = dns.format_to(std::span{buffer}.first<caors::guid::text_size>());
  CHECK(text == "6ba7b810-9dad-11d1-80b4-00c04fd430c8");
  CHECK(text.data() == buffer.data());
  CHECK(buffer.back() == '!');
}

TEST_CASE("base - random guid carries version and variant", "[core]") {
  const auto id = caors::guid::v4();
  REQUIRE(id);
  CHECK((id->bytes()[6] >> 4) == 4);
  CHECK((id->bytes()[8] >> 6) == 2);
}

TEST_CASE("base - name guid hashes exact bytes across SHA-1 block boundaries", "[core]") {
  using caors::guid;
  CHECK(guid::v5(dns, "www.example.com") == guid::literal("2ed6657d-e927-568b-95e1-2665a8aea6a2"));
  CHECK(guid::v5(dns, "") == guid::literal("4ebd0208-8328-5d69-8c44-ec50939c0967"));
  CHECK(guid::v5(dns, std::string_view{"a\0b", 3}) ==
        guid::literal("0a63f66b-e02f-5d2d-9fd4-aad819cf5352"));
  CHECK(guid::v5(dns, std::string(39, 'a')) ==
        guid::literal("5824f981-4282-59d4-9716-acb6d741350e"));
  CHECK(guid::v5(dns, std::string(40, 'a')) ==
        guid::literal("39f39c20-db47-5131-8879-62f8f67f9014"));
  CHECK(guid::v5(dns, std::string(48, 'a')) ==
        guid::literal("7280cc42-274a-5c4a-91fc-ae23f853eeb7"));
  CHECK(guid::v5(dns, std::string(120, 'a')) ==
        guid::literal("49904e19-4ad3-559a-9752-2e407633e28f"));
}

TEST_CASE("core - guid accepts uppercase text and formats lowercase", "[core]") {
  const auto parsed = caors::guid::parse("2F6D1F64-7A3A-4DB2-9A2D-123456789ABC");

  REQUIRE(parsed.has_value());
  CHECK(parsed->string() == "2f6d1f64-7a3a-4db2-9a2d-123456789abc");
}

TEST_CASE("core - guid hash preserves 64 bit result and folds 32 bit result", "[core]") {
  const auto value = caors::guid::from_bytes(
      caors::guid::byte_array{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
  constexpr auto expected =
      static_cast<std::size_t>(sizeof(std::size_t) == 8 ? 0xa069b9bf124863c3ULL : 0xb221da7cULL);
  CHECK(caors::guid_hash{}(value) == expected);
}

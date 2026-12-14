// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"

#include <catch2/catch_all.hpp>

namespace {
using namespace caors;
using namespace caors::serialization;

TEST_CASE("自描述格式对读写执行相同的逻辑和字节上限", "[serialization][limits]") {
  std::array bytes{std::byte{1}, std::byte{2}};
  std::array entries{sequence_element{{}, *value::text("abcdefghijklmno")},
                     sequence_element{{}, value{shared_byte_buffer::copy(bytes)}}};
  auto source = value::sequence(sequence_mode::positional, entries);
  REQUIRE(source);
  auto text = json::encode(*source);
  auto binary = messagepack::encode(*source);
  REQUIRE(text);
  REQUIRE(binary);

  auto check = [&](value_format_limits limits, bool allowed) {
    CHECK(bool(json::encode(*source, limits)) == allowed);
    CHECK(bool(messagepack::encode(*source, limits)) == allowed);
    CHECK(bool(json::decode(*text, limits)) == allowed);
    CHECK(bool(messagepack::decode(binary->view(), limits)) == allowed);
  };
  check({.max_nodes = 3,
         .max_depth = 2,
         .max_container_items = 2,
         .max_string_bytes = 15,
         .max_binary_bytes = 2},
        true);
  check({.max_nodes = 2}, false);
  check({.max_depth = 1}, false);
  check({.max_depth = 257}, false);
  check({.max_container_items = 1}, false);
  check({.max_string_bytes = 14}, false);
  check({.max_binary_bytes = 1}, false);

  for (auto cut : {0U, 1U}) {
    value_format_limits j{.max_bytes = text->size() - cut};
    value_format_limits m{.max_bytes = binary->view().size() - cut};
    CHECK(bool(json::encode(*source, j)) == (cut == 0));
    CHECK(bool(json::decode(*text, j)) == (cut == 0));
    CHECK(bool(messagepack::encode(*source, m)) == (cut == 0));
    CHECK(bool(messagepack::decode(binary->view(), m)) == (cut == 0));
  }
}
} // namespace

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/json/value.h"
#include "caors/serialization/messagepack/value.h"
#include <array>
#include <catch2/catch_all.hpp>
#include <cstdint>
#include <span>

TEST_CASE("自描述格式拒绝布尔键并允许布尔值", "[serialization]") {
  namespace ser = caors::serialization;
  constexpr std::string_view json =
      R"({"$format":"caors.value","$version":1,"$value":{"$kind":"map","$value":[[{"$kind":"bool","$value":true},{"$kind":"bool","$value":false}]]}})";
  CHECK_FALSE(ser::json::decode(json));
  // ["caors.value", 1, {true: false}]
  const std::uint8_t bytes[]{0x93, 0xab, 'c', 'a', 'o', 'r', 's', '.', 'v', 'a', 'l', 'u', 'e',
                             1, 0x81, 0xc3, 0xc2};
  CHECK_FALSE(ser::messagepack::decode(std::as_bytes(std::span{bytes})));

  using namespace caors::data;
  const auto map =
      value::map(std::array{map_entry{value::text("enabled").value(), value{false}}}).value();
  CHECK(ser::json::decode(ser::json::encode(map).value()).value() == map);
  CHECK(ser::messagepack::decode(ser::messagepack::encode(map).value().view()).value() == map);
}

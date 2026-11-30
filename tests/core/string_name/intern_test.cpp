// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/string_name.h"

#include <catch2/catch_all.hpp>

#include <string>

TEST_CASE("core - string names are interned", "[core]") {
  const caors::string_name first{"caors.test.sample"};
  const caors::string_name second{"caors.test.sample"};
  const caors::string_name other{"caors.test.other"};

  CHECK(first);
  CHECK(first == second);
  CHECK(first != other);
  CHECK(first.view() == "caors.test.sample");
  CHECK(first.to_string() == "caors.test.sample");

  auto found = caors::string_name::find("caors.test.sample");
  REQUIRE(found.has_value());
  CHECK(*found == first);
  CHECK_FALSE(caors::string_name::find("caors.test.not_interned").has_value());
}

TEST_CASE("core - interned names keep their own bytes through table growth", "[core]") {
  std::string source(200, 'x');
  source[100] = '\0';
  const std::string expected = source;
  const caors::string_name name{source};
  const char* bytes = name.view().data();
  source.assign(200, 'y');
  for (int i = 0; i < 512; ++i) {
    const caors::string_name inserted{"caors.test.name.growth." + std::to_string(i)};
    REQUIRE(inserted);
  }
  CHECK(name.view().data() == bytes);
  REQUIRE(name.view() == expected);
  CHECK(caors::string_name::find(expected) == name);
  CHECK_FALSE(caors::string_name::find(std::string_view{expected}.substr(0, 100)).has_value());
}

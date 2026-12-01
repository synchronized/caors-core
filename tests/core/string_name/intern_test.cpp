// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/string_name.h"

#include "caors/base/memory_resource.h"

#include <catch2/catch_all.hpp>

#include <string>
#include <unordered_set>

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

TEST_CASE("core - text queries use the cached string name hash without interning", "[core]") {
  const std::string_view text{"actor\0state", 11};
  const std::string_view miss{"actor\0other", 11};
  const caors::string_name name{text};
  std::unordered_set<caors::string_name, caors::string_name_hash, std::equal_to<>> names{
      caors::string_name{}, name};

  CHECK(std::hash<caors::string_name>{}(name) == caors::string_name_hash{}(text));
  CHECK(names.contains(text));
  CHECK(names.contains(std::string_view{}));
  CHECK_FALSE(names.contains(miss));
  CHECK_FALSE(caors::string_name::find(miss).has_value());
}

TEST_CASE("驻留表对节点与长文本计费，命中后查询无需再次分配", "[core]") {
  const auto tag = caors::base::register_memory_tag("caors.string_name");
  std::string text = "caors.test.string_name.tag.";
  text.append(2048, 'x');
  while (caors::string_name::find(text)) {
    text += 'x';
  }
  const auto before = caors::base::statistics(tag);
  const caors::string_name stored{text};
  const auto after = caors::base::statistics(tag);
  CHECK(after.live_bytes >= before.live_bytes + text.size());
  REQUIRE(caors::string_name::find(text) == stored);
  CHECK(caors::string_name{text} == stored);
  CHECK(caors::base::statistics(tag).allocation_count == after.allocation_count);
}

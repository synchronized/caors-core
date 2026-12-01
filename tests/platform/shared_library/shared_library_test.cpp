// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/shared_library.h"

#include <catch2/catch_all.hpp>

#include <filesystem>
#include <type_traits>

static_assert(!std::is_copy_constructible_v<caors::platform::shared_library>);
static_assert(!std::is_copy_assignable_v<caors::platform::shared_library>);
static_assert(std::is_nothrow_move_constructible_v<caors::platform::shared_library>);
static_assert(std::is_nothrow_move_assignable_v<caors::platform::shared_library>);

TEST_CASE("platform shared library - default and close are empty", "[platform]") {
  caors::platform::shared_library library;

  CHECK_FALSE(library.loaded());
  CHECK(library.path().empty());
  CHECK(library.find_symbol("missing") == nullptr);
  static_assert(std::is_same_v<decltype(library.close()),
                               caors::result<void, caors::platform::library_errc>>);
  CHECK(library.close());
  CHECK(library.close());
}

TEST_CASE("platform shared library - rejects invalid paths", "[platform]") {
  const auto empty = caors::platform::shared_library::open({});
  REQUIRE_FALSE(empty);
  using caors::platform::library_errc;
  CHECK(empty.error() == library_errc::invalid_path);
  const std::error_code code = empty.error();
  CHECK(code == library_errc::invalid_path);
  CHECK(std::string_view{code.category().name()} == "caors.platform.library");

  const auto embedded = caors::platform::shared_library::open(std::string{"abc\0def", 7});
  REQUIRE_FALSE(embedded);
  CHECK(embedded.error() == library_errc::invalid_path);

  const std::filesystem::path missing =
      std::filesystem::current_path() / "caors_missing_shared_library_for_test";
  const auto absent = caors::platform::shared_library::open(missing);
  REQUIRE_FALSE(absent);
  CHECK(absent.error() == library_errc::not_found);

  const auto directory = caors::platform::shared_library::open(std::filesystem::current_path());
  REQUIRE_FALSE(directory);
  CHECK(directory.error() == library_errc::load_failed);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform.h"

#include <catch2/catch_all.hpp>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

using caors::platform::virtual_region;
static_assert(std::is_nothrow_move_constructible_v<virtual_region>);
static_assert(!std::is_copy_constructible_v<virtual_region>);

TEST_CASE("平台虚拟地址按页提交、回收并整段释放", "[platform][vm]") {
  const auto granularity = caors::platform::allocation_granularity();
#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_LINUX
  const auto page = caors::platform::page_size();
  REQUIRE(page);
  REQUIRE(granularity);
  REQUIRE(*granularity % *page == 0);
  CHECK(virtual_region::reserve(0).error() == std::errc::invalid_argument);
  CHECK(virtual_region::reserve(std::numeric_limits<std::size_t>::max()).error() ==
        std::errc::value_too_large);
  auto region = virtual_region::reserve(*page + 1);
  REQUIRE(region);
  REQUIRE(region->data() != nullptr);
  CHECK(reinterpret_cast<std::uintptr_t>(region->data()) % *granularity == 0);
  REQUIRE(region->size() == *page * 2);
  CHECK_FALSE(region->commit(1, *page));
  CHECK_FALSE(region->commit(0, 1));
  CHECK_FALSE(region->decommit(0, 0));
  CHECK_FALSE(region->decommit(*page, region->size()));
  CHECK_FALSE(region->commit(std::numeric_limits<std::size_t>::max(), *page));
  REQUIRE(region->can_modify());
  REQUIRE(region->commit(0, region->size()));
  region->data()[0] = std::byte{42};
  region->data()[*page] = std::byte{21};
  REQUIRE(region->decommit(*page, *page));
  REQUIRE(region->commit(*page, *page));
  region->data()[*page] = std::byte{7};
  auto* base = region->data();
  auto moved = std::move(*region);
  CHECK(region->size() == 0);
  REQUIRE(region->release());
  REQUIRE(moved.data() == base);
  CHECK(moved.data()[0] == std::byte{42});
  CHECK(moved.data()[*page] == std::byte{7});
  auto destination = virtual_region::reserve(*page);
  REQUIRE(destination);
  *destination = std::move(moved);
  CHECK_FALSE(moved.can_modify());
  REQUIRE(destination->data() == base);
  REQUIRE(destination->release());
  CHECK(destination->data() == nullptr);
  CHECK_FALSE(destination->commit(0, *page));
  REQUIRE(destination->release());
#else
  CHECK(granularity.error() == std::errc::not_supported);
  CHECK(virtual_region::reserve(65536).error() == std::errc::not_supported);
#endif
}

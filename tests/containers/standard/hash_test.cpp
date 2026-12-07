// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：containers_core_containers_hash_containers_use_caors_allocator_factories_test.cpp

#include "caors/containers/string.h"
#include "caors/containers/unordered_map.h"
#include "caors/containers/unordered_set.h"
#include "caors/memory/tracking.h"

#include <catch2/catch_all.hpp>

TEST_CASE("core containers - hash containers use the selected allocator", "[core]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());

  using table = caors::containers::unordered_map<int, caors::containers::string>;
  table names{table::allocator_type{tracking}};
  names.emplace(1, caors::containers::string{"one", caors::memory::allocator<char>{&tracking}});

  caors::containers::unordered_set<int> ids{caors::memory::allocator<int>{tracking}};
  ids.insert(1);

  REQUIRE(names.find(1) != names.end());
  CHECK(names.find(1)->second == "one");
  CHECK(ids.contains(1));
  CHECK(tracking.statistics().allocation_count > 0);
}

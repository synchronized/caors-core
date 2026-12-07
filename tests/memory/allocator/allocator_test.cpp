// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

// 原测试文件：memory_allocator_allocator_adapts_resources_for_standard_containers_test.cpp

#include "caors/containers/string.h"
#include "caors/containers/unordered_map.h"
#include "caors/containers/vector.h"
#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#include <string_view>

TEST_CASE("memory - allocator adapts resources for standard containers", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());
  caors::containers::vector<int> values{caors::memory::allocator<int>(&tracking)};

  values.push_back(1);
  values.push_back(2);
  values.push_back(3);

  CHECK(values[0] == 1);
  CHECK(values[1] == 2);
  CHECK(values[2] == 3);
  CHECK(tracking.statistics().allocation_count > 0);
  CHECK(tracking.statistics().bytes_allocated >= sizeof(int) * values.size());
}

// 原测试文件：memory_allocator_caors_container_factories_follow_caors_default_resource_test.cpp

#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#include <string_view>

TEST_CASE("memory - containers accept an explicit resource", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());

  {
    caors::containers::vector<int> values{caors::memory::allocator<int>{tracking}};
    values.reserve(8);
    values.push_back(42);

    auto text = caors::containers::make_string(&tracking);
    CHECK(text.get_allocator().resource() == &tracking);
    text.assign(std::string_view{"tracked"});

    CHECK(values[0] == 42);
    CHECK(text == "tracked");
  }

  CHECK(caors::containers::make_string().get_allocator().resource() ==
        &caors::memory::default_resource());
  CHECK(caors::containers::vector<int>{}.get_allocator().resource() ==
        &caors::memory::default_resource());
  CHECK(tracking.statistics().allocation_count > 0);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：memory_allocator_caors_containers_route_through_selected_resource_test.cpp

#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#include <string_view>

TEST_CASE("memory - caors containers route through selected resource", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());

  caors::containers::vector<int> values{caors::memory::allocator<int>{&tracking}};
  values.push_back(1);
  values.push_back(2);
  values.push_back(3);

  caors::containers::string text{caors::memory::allocator<char>{&tracking}};
  text = "Ada";

  using table = caors::containers::unordered_map<int, caors::containers::string>;
  table map{table::allocator_type{tracking}};
  map.emplace(7, caors::containers::string{"seven", caors::memory::allocator<char>{&tracking}});

  CHECK(values.size() == 3);
  CHECK(text == "Ada");
  CHECK(map.find(7) != map.end());
  CHECK(tracking.statistics().allocation_count > 0);
}

// 原测试文件：memory_allocator_make_and_destroy_use_the_selected_resource_test.cpp

#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#include <string_view>

TEST_CASE("memory - make and destroy use the selected resource", "[memory]") {
  struct object {
    explicit object(int value) : value(value) {}
    int value = 0;
  };

  caors::tracking_resource tracking(&caors::memory::default_resource());

  object* ptr = caors::make<object>(&tracking, 42);

  REQUIRE(ptr != nullptr);
  CHECK(ptr->value == 42);
  CHECK(tracking.statistics().allocation_count == 1);

  caors::destroy(ptr, &tracking);

  CHECK(tracking.statistics().deallocation_count == 1);
  CHECK(tracking.statistics().bytes_in_use == 0);
}

// 原测试文件：memory_allocator_make_propagates_resource_to_allocator_aware_values_test.cpp

#include "caors/memory.h"

#include <catch2/catch_all.hpp>

#include <string_view>

TEST_CASE("memory - make propagates resource to allocator-aware values", "[memory]") {
  caors::tracking_resource tracking(&caors::memory::default_resource());

  auto* values = caors::make<caors::containers::vector<caors::containers::string>>(&tracking);

  REQUIRE(values != nullptr);
  CHECK(values->get_allocator().resource() == &tracking);

  values->reserve(2);
  values->emplace_back("alpha");

  REQUIRE(values->size() == 1);
  CHECK(values->front() == "alpha");
  CHECK(values->front().get_allocator().resource() == &tracking);
  CHECK(tracking.statistics().allocation_count >= 2);

  caors::destroy(values, &tracking);

  CHECK(tracking.statistics().bytes_in_use == 0);
  CHECK(tracking.statistics().allocation_count == tracking.statistics().deallocation_count);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/vector.h"
#include "caors/memory.h"

#include <catch2/catch_all.hpp>

TEST_CASE("复制构造回到默认资源，跨资源赋值保留目标分配器", "[memory]") {
  caors::tracking_resource source{&caors::default_resource()};
  caors::tracking_resource target{&caors::default_resource()};
  {
    caors::vector<int> input{caors::allocator<int>{source}};
    input.assign(16, 42);
    auto copy = input;
    CHECK(copy.get_allocator().resource() == &caors::default_resource());
    CHECK(copy == input);
    caors::vector<int> output{caors::allocator<int>{target}};
    output = input;
    CHECK(output.get_allocator().resource() == &target);
    CHECK(output == input);
    auto* address = input.data();
    auto moved = std::move(input);
    CHECK(moved.get_allocator().resource() == &source);
    CHECK(moved.data() == address);
    output = std::move(moved);
    CHECK(output.get_allocator().resource() == &target);
    CHECK(output.data() != address);
    CHECK(output == copy);
  }
  CHECK(source.statistics().bytes_in_use == 0);
  CHECK(target.statistics().bytes_in_use == 0);
}

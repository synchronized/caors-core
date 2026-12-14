// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/containers/vector.h"
#include "caors/core/byte_buffer.h"
#include "caors/memory.h"

static_assert(!CAORS_HAS_EXCEPTIONS);

int main() {
  caors::tracking_resource resource{&caors::default_resource()};
  caors::memory_budget budget{32};
  {
    caors::vector<int> values{caors::allocator<int>{resource}};
    values.push_back(42);
    auto copy = values;
    if (copy.front() != 42 || copy.get_allocator().resource() != &caors::default_resource())
      return 1;
    caors::byte_buffer temporary{resource};
    temporary.resize(2);
    if (std::move(temporary).freeze())
      return 5;
    caors::byte_buffer bytes{budget};
    if (!bytes.try_reserve(32) || bytes.try_reserve(64))
      return 2;
    bytes.resize(2);
    auto frozen = std::move(bytes).freeze();
    if (!frozen || !frozen->slice(1, 1) || frozen->slice(2, 1) || budget.used() != 32)
      return 3;
  }
  if (budget.used() || resource.statistics().bytes_in_use)
    return 4;
}

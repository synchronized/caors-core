// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/heap/memory_tag.h"
#include "caors/memory/memory_block.h"
#include "memory_backend_test_support.h"

using namespace caors::tests::memory_backend;
TEST_CASE("memory - default allocations use the fixed system resource", "[memory]") {
  callback_memory_state state;
  caors::memory::callback_memory_resource resource(&test_allocate, &test_deallocate, &state);

  const auto before = caors::memory::statistics({});
  auto owned = caors::memory::allocate_block(24, 32);
  CHECK(owned.resource() == &caors::memory::default_resource());
  CHECK(owned.resource() == &caors::memory::resource({}));
  CHECK(caors::memory::statistics({}).live_bytes == before.live_bytes + 24);
  owned.reset();
  CHECK(caors::memory::statistics({}).live_bytes == before.live_bytes);

  auto selected = caors::memory::allocate_block(24, 32, &resource);
  CHECK(selected.resource() == &resource);
  selected.reset();
  CHECK(state.allocate_count == 1);
  CHECK(state.deallocate_count == 1);
}

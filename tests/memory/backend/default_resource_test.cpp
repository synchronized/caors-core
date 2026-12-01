// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "memory_backend_test_support.h"

using namespace caors::tests::memory_backend;
TEST_CASE("memory - default allocations use the fixed system resource", "[memory]") {
  callback_memory_state state;
  caors::memory::callback_memory_resource resource(&test_allocate, &test_deallocate, &state);

  CHECK(caors::get_default_memory_resource() == &caors::get_system_memory_resource());
  CHECK(caors::get_default_memory_resource() == &caors::base::default_resource());
  CHECK(&caors::process_resource() == &caors::get_system_memory_resource());
  auto owned = caors::allocate_block(24, 32);
  CHECK(owned.resource() == caors::get_default_memory_resource());
  auto selected = caors::allocate_block(24, 32, &resource);
  CHECK(selected.resource() == &resource);
  selected.reset();
  CHECK(state.allocate_count == 1);
  CHECK(state.deallocate_count == 1);
}

TEST_CASE("memory - library resource remains a process resource compatibility alias", "[memory]") {
  CHECK(&caors::library_resource() == &caors::process_resource());
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_block.h"
#include "memory_backend_test_support.h"

using namespace caors::tests::memory_backend;
TEST_CASE("memory - invalid alignment is rejected", "[memory]") {
  auto& resource = caors::memory::default_resource();

  CHECK_FALSE(caors::memory::try_allocate_block(32, 3, &resource));
#if CAORS_HAS_EXCEPTIONS
  CHECK_THROWS_AS(caors::allocate(32, 3, &resource), std::invalid_argument);
#endif
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/memory_block.h"
#include "memory_backend_test_support.h"

using namespace caors::tests::memory_backend;
TEST_CASE("memory - invalid alignment is rejected", "[memory]") {
  auto& resource = caors::base::default_resource();

  CHECK_FALSE(caors::core::try_allocate_block(32, 3, &resource));
#if CAORS_HAS_EXCEPTIONS
  CHECK_THROWS_AS(caors::allocate(32, 3, &resource), std::invalid_argument);
#endif
}

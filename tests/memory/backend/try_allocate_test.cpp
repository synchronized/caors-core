// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_block.h"
#include "memory_backend_test_support.h"

#include <cstdlib>
#include <exception>

using namespace caors::tests::memory_backend;
// 无异常构建的上游 PMR 无法返回失败，单独启动进程以检查终止分支。
TEST_CASE("memory - null callback allocation follows the configured failure policy",
          "[.pmr-oom]") {
  callback_memory_state state;
  caors::memory::callback_memory_resource resource(&test_failed_allocate, &test_deallocate, &state);

#if CAORS_HAS_EXCEPTIONS
  CHECK_FALSE(caors::memory::try_allocate_block(48, 32, &resource));
  CHECK(state.allocate_count == 1);
  CHECK(state.deallocate_count == 0);
  CHECK(state.last_size == 48);
  CHECK(state.last_alignment == 32);

  CHECK_THROWS_AS(resource.allocate(48, 32), std::bad_alloc);
#else
  std::set_terminate([] { std::_Exit(EXIT_SUCCESS); });
  (void)caors::memory::try_allocate_block(48, 32, &resource);
  FAIL("上游 PMR 分配失败后仍然返回");
#endif
}

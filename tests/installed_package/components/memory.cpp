// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/arena/arena_resource.h"
#include "caors/memory/budget/memory_budget.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/resource.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Memory 向调用方传播了 GLM 设置"
#endif

int main() {
  caors::memory::arena_resource arena{64};
  {
    caors::memory::arena_scope scope{arena};
    (void)scope.resource()->allocate(8, 8);
  }
  if (arena.statistics().bytes_in_use != 0)
    return 1;
  caors::memory::memory_budget budget{8};
  {
    const auto reservation = budget.try_reserve(8);
    if (!reservation || budget.try_reserve(1))
      return 1;
  }
  if (budget.used() != 0)
    return 1;
  auto* object = caors::memory::make<int>(42);
  const auto value = *object;
  caors::memory::destroy(object);
  auto block = caors::memory::allocate_block(32, 16);
  const auto allocation = block.release();
  allocation.resource->deallocate(allocation.data, allocation.size, allocation.alignment);
  return value == 42 && !block && allocation.size == 32 && allocation.alignment == 16 ? 0 : 1;
}

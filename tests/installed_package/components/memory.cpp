// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/allocator.h"
#include "caors/memory/arena_resource.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/heap.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/memory_budget.h"
#include "caors/memory/memory_resource.h"
#include "caors/memory/memory_tag.h"
#include "caors/memory/resource.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Memory 向调用方传播了 GLM 设置"
#endif

int main() {
  const auto tag = caors::memory::register_memory_tag("consumer");
  caors::memory::allocator<int> alloc{caors::memory::resource(tag)};
  auto* ints = alloc.allocate(2);
  auto* raw = caors::memory::heap_allocate(32, 32, tag);
  const auto live = caors::memory::statistics(tag).live_bytes;
  caors::memory::heap_deallocate(raw);
  alloc.deallocate(ints, 2);
  if (live != 32 + 2 * sizeof(int) || caors::memory::statistics(tag).live_bytes != 0)
    return 1;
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

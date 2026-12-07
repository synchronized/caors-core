// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_block.h"
#include "caors/memory/resource.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Memory 向调用方传播了 GLM 设置"
#endif

int main() {
  auto* object = caors::memory::make<int>(42);
  const auto value = *object;
  caors::memory::destroy(object);
  auto block = caors::memory::allocate_block(32, 16);
  const auto allocation = block.release();
  allocation.resource->deallocate(allocation.data, allocation.size, allocation.alignment);
  return value == 42 && !block && allocation.size == 32 && allocation.alignment == 16 ? 0 : 1;
}

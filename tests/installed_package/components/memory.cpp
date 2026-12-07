// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Memory 向调用方传播了 GLM 设置"
#endif

int main() {
  auto* object = caors::memory::make<int>(42);
  const auto value = *object;
  caors::memory::destroy(object);
  return value == 42 ? 0 : 1;
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include <caors/base/memory_resource.h>

int main() {
  auto& resource = caors::base::default_resource();
  void* block = resource.allocate(16, 8);
  resource.deallocate(block, 16, 8);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_containers.h"
#include "caors/memory.h"

#include <iostream>

int main() {
  caors::memory::debug_tracking_resource debug(&caors::memory::default_resource());

  void* buffer = debug.allocate_debug(128, 64, "temporary-buffer");

  caors::integration::live_allocation_snapshot snapshot{caors::memory::default_resource()};
  const bool captured = snapshot.refresh(debug);
  debug.deallocate(buffer, 128, 64);
  if (!captured)
    return 1;
  for (const auto& record : snapshot.records()) {
    std::cout << "live allocation: " << record.size << " bytes";
    if (record.label != nullptr) {
      std::cout << ", label: " << record.label;
    }
    std::cout << '\n';
  }

  const caors::memory::memory_debug_statistics stats = debug.debug_statistics();
  std::cout << "invalid deallocations: " << stats.invalid_deallocation_count << '\n';
  std::cout << "mismatched deallocations: " << stats.mismatched_deallocation_count << '\n';

  return 0;
}

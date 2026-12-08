// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/integration/memory_containers.h"
#include "caors/memory/tracking.h"

#include <string_view>

int main() {
  using namespace caors;
  memory::tracking_resource output;
  {
    integration::live_allocation_snapshot snapshot{output};
    {
      char label[] = "scene";
      memory::debug_tracking_resource source;
      void* block = source.allocate_debug(48, 16, label);
      const bool ok = snapshot.refresh(source);
      source.deallocate(block, 48, 16);
      label[0] = 'X';
      if (!ok)
        return 1;
    }
    auto records = snapshot.records();
    if (records.size() != 1 || records[0].size != 48 || !records[0].label ||
        std::string_view{records[0].label} != "scene" || !records[0].file_name ||
        !records[0].line || output.statistics().bytes_in_use == 0)
      return 2;
  }
  return output.statistics().bytes_in_use == 0 ? 0 : 3;
}

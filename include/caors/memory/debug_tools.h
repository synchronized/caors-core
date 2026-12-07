// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/debug_tracking.h"
#include "caors/memory/resource/allocator.h"

#include <vector>

namespace caors::memory {

/** @brief 将调试分配器的存活分配记录收集为 CAORS 动态数组。 */
[[nodiscard]] inline std::vector<memory_debug_record, allocator<memory_debug_record>>
collect_live_allocations(const debug_tracking_resource& resource,
                         memory_resource* output_resource = nullptr) {
  using records_type = std::vector<memory_debug_record, allocator<memory_debug_record>>;
  records_type records{allocator<memory_debug_record>{output_resource}};
  records.reserve(resource.live_allocation_count());
  resource.for_each_live_allocation(
      [](const memory_debug_record& record, void* user_data) {
        auto* output = static_cast<records_type*>(user_data);
        output->push_back(record);
      },
      &records);
  return records;
}

} // namespace caors::memory

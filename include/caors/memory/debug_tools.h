// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/allocator.h"
#include "caors/memory/debug_tracking.h"

#include <algorithm>
#include <vector>

namespace caors::memory {

/** @brief 将调试分配器的存活分配记录收集为数组。文本仍借用原存储，输出资源只在源锁外分配。 */
[[nodiscard]] inline std::vector<memory_debug_record, allocator<memory_debug_record>>
collect_live_allocations(const debug_tracking_resource& resource,
                         memory_resource* output_resource = nullptr) {
  using records_type = std::vector<memory_debug_record, allocator<memory_debug_record>>;
  records_type records{allocator<memory_debug_record>{output_resource}};
  auto needed = resource.live_allocation_count();
  for (;;) {
    records.resize(needed);
    const auto count = resource.copy_live_allocations(records);
    if (count <= needed) {
      records.resize(count);
      return records;
    }
    // 竞争增长时至少翻倍，直到容器上限；无法分配时沿用 vector 的失败语义。
    needed = (std::max)(count, needed + (std::min)(needed, records.max_size() - needed));
  }
}

} // namespace caors::memory

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/memory/debug_tracking.h"

#include <span>

namespace caors::integration {

/** @brief 在宿主指定的资源上保存存活分配记录及其文本。输出资源须活过快照。 */
class CAORS_API live_allocation_snapshot final {
public:
  explicit live_allocation_snapshot(memory::memory_resource& output)
      : records_(0, memory::allocator<memory::memory_debug_record>{&output}),
        text_(0, memory::allocator<char>{&output}) {}
  live_allocation_snapshot(const live_allocation_snapshot&) = delete;
  live_allocation_snapshot& operator=(const live_allocation_snapshot&) = delete;
  live_allocation_snapshot(live_allocation_snapshot&&) noexcept = default;

  /** @brief 在一次加锁遍历中取得完整结果。容量持续变化或超出容器上限时返回 false。
   * 输出分配在源锁外进行，分配异常向上传播。失败保留上次结果。同一快照由调用方同步。 */
  [[nodiscard]] bool refresh(const memory::debug_tracking_resource& source);

  /** @brief 视图有效至下一次成功刷新或快照销毁。ptr 仅标识采集时的地址。 */
  [[nodiscard]] std::span<const memory::memory_debug_record> records() const noexcept {
    return records_;
  }

private:
  containers::vector<memory::memory_debug_record> records_;
  containers::vector<char> text_;
};

} // namespace caors::integration

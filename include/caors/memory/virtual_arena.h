// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"
#include "caors/platform/virtual_memory.h"

namespace caors::memory {

/** @brief 任务或批次独占的线性 PMR 资源。容器借用本对象，须在它之前析构。所有操作由调用方同步。 */
class CAORS_API virtual_arena final : public memory_resource {
public:
  /** @brief 创建空资源。先 reserve，再进行分配。 */
  virtual_arena() noexcept = default;
  virtual_arena(const virtual_arena&) = delete;
  virtual_arena& operator=(const virtual_arena&) = delete;

  /** @brief 预留连续地址。已有区域时返回错误，原区域保持有效。 */
  [[nodiscard]] result<void, std::error_code> reserve(std::size_t bytes) noexcept;
  /** @brief 线性分配，成功才推进游标。alignment 须为非零二次幂，容量不足可以改用较小请求。 */
  [[nodiscard]] result<void*, std::error_code>
  try_allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t)) noexcept;
  /** @brief 当前区域允许分配。系统页操作失败后停止新分配，存量对象仍可使用和析构。 */
  [[nodiscard]] bool can_allocate() const noexcept { return region_.can_modify(); }
  /** @brief 当前逻辑游标，包含对齐填充。 */
  [[nodiscard]] std::size_t used() const noexcept { return used_; }
  /** @brief 回到区域起点，保留已提交页。须先销毁所有对象、容器并结束借用。 */
  [[nodiscard]] result<void, std::error_code> reset() noexcept;
  /** @brief 回收游标后完整空闲页。失败可能已改变尾页，此时只能使用存量对象并最终整段释放。 */
  [[nodiscard]] result<void, std::error_code> trim() noexcept;
  /** @brief 全部借用结束后整段释放。失败保留所有权供重试，析构遵循 virtual_region 的报告规则。 */
  [[nodiscard]] result<void, std::error_code> release() noexcept;

private:
  [[nodiscard]] std::size_t page_end(std::size_t offset) const noexcept;
  void* do_allocate(std::size_t bytes, std::size_t alignment) override;
  void do_deallocate(void*, std::size_t, std::size_t) noexcept override {}
  bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }

  platform::virtual_region region_;
  std::size_t page_{};
  std::size_t used_{};
  std::size_t committed_{};
};
} // namespace caors::memory

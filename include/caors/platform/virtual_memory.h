// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/result.h"

#include <cstddef>
#include <system_error>

namespace caors::platform {

/** @brief 查询系统选择预留基址时的对齐粒度（字节）。无 VM 后端时返回 not_supported。 */
[[nodiscard]] CAORS_API result<std::size_t, std::error_code> allocation_granularity() noexcept;

/** @brief 独占一段连续虚拟地址。页操作、移动和释放与所有借用的同步由调用方负责。 */
class CAORS_API virtual_region {
public:
  /** @brief 创建空所有者。 */
  virtual_region() noexcept = default;
  virtual_region(const virtual_region&) = delete;
  virtual_region& operator=(const virtual_region&) = delete;
  /** @brief 转移所有权及页操作状态，源对象变为空。 */
  virtual_region(virtual_region&& other) noexcept;
  /** @brief 接管源区域，原区域按析构规则清理。需要处理释放错误时应先显式 release。 */
  virtual_region& operator=(virtual_region&& other) noexcept;
  /** @brief 尝试整段释放一次。失败时向标准错误报告，继续执行，映射可能保留至进程退出。 */
  ~virtual_region() noexcept;

  /** @brief 保留至少 bytes 字节，实际大小向上取整到页。零长度无效；无 VM 后端时返回 not_supported。
   */
  [[nodiscard]] static result<virtual_region, std::error_code> reserve(std::size_t bytes) noexcept;
  /** @brief 借用保留区基址，空对象返回 nullptr。只有成功提交的有效页面可访问。 */
  [[nodiscard]] std::byte* data() const noexcept { return base_; }
  /** @brief 实际保留字节数，空对象为零。 */
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  /** @brief 非空且允许新的页操作。原生页操作失败可能已改变目标范围，此时只允许整段释放。 */
  [[nodiscard]] bool can_modify() const noexcept { return size_ != 0 && !release_only_; }

  /** @brief 使指定范围可读写。偏移与非零长度须按页对齐并位于区域内。成功不承诺物理驻留。 */
  [[nodiscard]] result<void, std::error_code> commit(std::size_t offset,
                                                     std::size_t bytes) noexcept;
  /** @brief 撤销目标页的访问并丢弃旧内容。对齐要求同 commit，调用前须结束范围内对象和借用。 */
  [[nodiscard]] result<void, std::error_code> decommit(std::size_t offset,
                                                       std::size_t bytes) noexcept;
  /** @brief
   * 调用前结束全部借用。成功清空所有者；失败返回系统错误并保留基址与大小供重试。空对象成功。 */
  [[nodiscard]] result<void, std::error_code> release() noexcept;

private:
  virtual_region(std::byte* base, std::size_t size, std::size_t page) noexcept
      : base_(base), size_(size), page_(page) {}
  [[nodiscard]] std::error_code check_range(std::size_t offset, std::size_t bytes) const noexcept;
  void cleanup() noexcept;

  std::byte* base_{};
  std::size_t size_{};
  std::size_t page_{};
  bool release_only_{};
};

} // namespace caors::platform

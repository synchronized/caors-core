// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/byte_buffer.h"

namespace caors {

/** @brief 固定容量的独占写入器。所有权可跨线程移交，同一实例不支持并发访问。
 * 异步写入时由后端操作持有，直到后端不再访问存储。取消等待不能提前销毁写入器。
 */
class byte_writer final {
public:
  /** @brief 在长期堆上创建清零的写入区并准备共享控制块，预算仅在本次调用中借用。
   * 超长返回 invalid_argument，预算不足或可恢复的分配失败返回 out_of_memory。
   */
  [[nodiscard]] static CAORS_API result<byte_writer>
  create(std::size_t capacity, const memory_budget* budget = nullptr) noexcept;

  byte_writer(byte_writer&&) noexcept = default;
  byte_writer& operator=(byte_writer&&) noexcept = default;

  /** @brief 借用固定写入区。移交后仅新所有者可管理借用，后端结束后不得继续写入。 */
  [[nodiscard]] std::span<std::byte> writable() & noexcept {
    if (!owner_ || !owner_->block)
      return {};
    return {static_cast<std::byte*>(owner_->block.data()), owner_->block.size()};
  }

  /** @brief 按后端实际完成结果发布已写入前缀，不再分配或复制载荷。
   * pending 保留写入器。其他结果消费写入器，失败时不发布，超长或重复提交返回
   * invalid_argument。调用方须保证终态报告前后端已停止访问，包括取消终态。
   */
  [[nodiscard]] CAORS_API result<shared_byte_buffer>
  finish(result<std::size_t> completed) && noexcept;

private:
  using backing = shared_byte_buffer::backing;
  explicit byte_writer(std::shared_ptr<backing> owner) noexcept : owner_(std::move(owner)) {}
  std::shared_ptr<backing> owner_;
};

} // namespace caors

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/diagnostics/logger.h"
#include "caors/memory/memory_block.h"

#include <mutex>

namespace caors::diagnostics {

/** @brief 预分配的多生产者、单消费者日志缓冲。资源须活过缓冲，宿主负责推进和静止期析构。 */
class CAORS_API log_buffer final : public log_sink {
public:
  /** @brief capacity 为记录条数，text_bytes 为总文本字节数，每槽均分，存放类别和正文。 */
  log_buffer(std::size_t capacity, std::size_t text_bytes,
             caors::memory::memory_resource* resource = nullptr);
  /** @brief 复制记录；满载、文本超预算或锁竞争时整条丢弃并计数。 */
  void write(const log_record& record) noexcept override;
  /** @brief 单消费者同步派发入口时已有的批次，返回已取走条数。失败项计数并继续。 */
  std::size_t drain(log_sink& destination) noexcept;
  /** @brief 写入端丢弃的总条数，饱和计数。 */
  [[nodiscard]] std::size_t dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
  }
  /** @brief 消费端抛出异常的条数，饱和计数。 */
  [[nodiscard]] std::size_t failures() const noexcept {
    return failures_.load(std::memory_order_relaxed);
  }

private:
  containers::vector<log_record> slots_;
  memory::memory_block text_;
  std::size_t stride_;
  std::size_t head_ = 0, size_ = 0;
  std::mutex mutex_;
  std::atomic<std::size_t> dropped_{0}, failures_{0};
};
} // namespace caors::diagnostics

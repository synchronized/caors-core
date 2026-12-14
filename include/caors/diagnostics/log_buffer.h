// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/diagnostics/logger.h"
#include "caors/memory/memory_block.h"

#include <array>
#include <mutex>

namespace caors::diagnostics {

/** @brief 只有正文可截断，结构化字段必须完整保留。 */
enum class log_overflow { drop, truncate_utf8 };
/** @brief 写入失败的互斥分类。 */
enum class log_drop { contention, full, oversized, invalid_utf8, closed, exhausted };

/** @brief 预分配的多生产者、单消费者日志缓冲。资源须活过缓冲，宿主负责推进和静止期析构。 */
class CAORS_API log_buffer final : public log_sink {
public:
  /** @brief capacity 为记录条数，text_bytes 为总文本字节数，每槽均分，存放全部文本字段。 */
  log_buffer(std::size_t capacity, std::size_t text_bytes,
             caors::memory_resource* resource = nullptr);
  /** @brief 显式选择正文超预算时的处理方式。 */
  log_buffer(std::size_t capacity, std::size_t text_bytes, log_overflow policy,
             caors::memory_resource* resource = nullptr);
  /** @brief 复制记录。默认整条丢弃超限项，截断模式只接纳合法 UTF-8 正文。 */
  void write(const log_record& record) noexcept override;
  /** @brief 单消费者同步派发入口时已有的批次，返回已取走条数。失败项计数并继续。 */
  std::size_t drain(log_sink& destination) noexcept;
  /** @brief 取当前接纳水位，稍后用 flushed 轮询消费是否完成。 */
  [[nodiscard]] std::uint64_t flush() const noexcept {
    return accepted_.load(std::memory_order_acquire);
  }
  /** @brief 水位内的回调都已返回或失败，不表示落盘。 */
  [[nodiscard]] bool flushed(std::uint64_t mark) const noexcept {
    return completed_.load(std::memory_order_acquire) >= mark;
  }
  /** @brief 停止接纳，返回最终水位。宿主继续 drain，不等待接收端回调。 */
  std::uint64_t close() noexcept;
  /** @brief 查询指定原因的饱和丢弃计数。 */
  [[nodiscard]] std::size_t dropped(log_drop reason) const noexcept {
    const auto i = static_cast<std::size_t>(reason);
    return i < reasons_.size() ? reasons_[i].load(std::memory_order_relaxed) : 0;
  }
  /** @brief 本缓冲实际截断正文的条数。 */
  [[nodiscard]] std::size_t truncated() const noexcept {
    return truncated_.load(std::memory_order_relaxed);
  }
  /** @brief 写入端丢弃的总条数，饱和计数。 */
  [[nodiscard]] std::size_t dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
  }
  /** @brief 消费端抛出异常的条数，饱和计数。 */
  [[nodiscard]] std::size_t failures() const noexcept {
    return failures_.load(std::memory_order_relaxed);
  }

private:
  caors::vector<log_record> slots_;
  caors::memory_block text_;
  std::size_t stride_;
  std::size_t head_ = 0, size_ = 0;
  std::mutex mutex_;
  log_overflow policy_;
  bool closed_{};
  std::array<std::atomic<std::size_t>, 6> reasons_{};
  std::atomic<std::size_t> truncated_{};
  std::atomic<std::uint64_t> accepted_{}, completed_{};
  std::atomic<std::size_t> dropped_{0}, failures_{0};
};
} // namespace caors::diagnostics

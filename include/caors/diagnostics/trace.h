// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <string_view>
#include <thread>

namespace caors::diagnostics {

/** @brief 同一线程上的完整区间。名称只在回调期间有效，时间来自 steady_clock。 */
struct trace_event {
  std::string_view name;
  std::chrono::steady_clock::time_point begin, end;
  std::thread::id thread;
};

/** @brief 同步接收完整区间。多生产者可并发进入 write，异步保存时须复制名称。 */
class CAORS_API trace_sink {
public:
  virtual ~trace_sink() = default;
  /** @brief 在区间所属线程交付记录。同线程重入本接收端会丢弃该条记录。 */
  void record(std::string_view name, std::chrono::steady_clock::time_point begin,
              std::chrono::steady_clock::time_point end) noexcept;
  /** @brief 同线程重入丢弃的记录数，饱和计数。 */
  [[nodiscard]] std::size_t reentrant() const noexcept {
    return reentrant_.load(std::memory_order_relaxed);
  }
  /** @brief write 抛出异常的次数，饱和计数。 */
  [[nodiscard]] std::size_t failures() const noexcept {
    return failures_.load(std::memory_order_relaxed);
  }

protected:
  /** @brief 在生产线程处理一条记录。启用异常时，record 隔离接收端抛出的异常。 */
  virtual void write(const trace_event& event) = 0;

private:
  std::atomic<std::size_t> reentrant_{0}, failures_{0};
};

/** @brief 同线程作用域计时。接收端和名称须活至析构；传空接收端时跳过读钟。 */
class scoped_zone final {
public:
  scoped_zone(trace_sink* sink, std::string_view name) noexcept : sink_(sink), name_(name) {
    if (sink_)
      begin_ = std::chrono::steady_clock::now();
  }
  ~scoped_zone() {
    if (sink_)
      sink_->record(name_, begin_, std::chrono::steady_clock::now());
  }
  scoped_zone(const scoped_zone&) = delete;
  scoped_zone& operator=(const scoped_zone&) = delete;

private:
  trace_sink* sink_;
  std::string_view name_;
  std::chrono::steady_clock::time_point begin_{};
};

} // namespace caors::diagnostics

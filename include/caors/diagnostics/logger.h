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

/** @brief 按严重程度递增的日志级别。 */
enum class log_level { debug, info, warning, error };

/** @brief 同步借用的日志。类别与正文只保证在本次回调期间有效。 */
struct log_record {
  log_level level;
  std::chrono::steady_clock::time_point timestamp;
  std::thread::id thread;
  std::string_view category;
  std::string_view text;
};

/** @brief 日志接收端。多个生产线程可同时调用，异步接收需自行复制记录。 */
class log_sink {
public:
  virtual ~log_sink() = default;
  /** @brief 同步处理记录。外部实现抛出的异常由 logger 或 log_buffer::drain 隔离。 */
  virtual void write(const log_record& record) = 0;
};

/** @brief 宿主持有的同步日志入口。允许并发写入，配置和析构须等待所有写入结束。 */
class CAORS_API logger final {
public:
  /** @brief 借用接收端至下一次配置或销毁。传入空指针关闭日志。 */
  void set_sink(log_sink* sink, log_level minimum = log_level::debug) noexcept {
    sink_ = sink;
    minimum_ = minimum;
  }
  /** @brief 是否已配置接收端并达到最低级别。 */
  [[nodiscard]] bool enabled(log_level level) const noexcept { return sink_ && level >= minimum_; }

  /** @brief 启用后才调用 make_text。返回的字符串或视图须可用于本次同步回调。 */
  template <typename Format>
  void write(log_level level, std::string_view category, Format&& make_text) noexcept {
    if (!enabled(level))
      return;
    auto send = [&](log_sink& sink) {
      auto&& text = make_text();
      sink.write(
          {level, std::chrono::steady_clock::now(), std::this_thread::get_id(), category, text});
    };
    deliver(&send,
            [](void* context, log_sink& sink) { (*static_cast<decltype(send)*>(context))(sink); });
  }
  /** @brief 在本入口因同线程重入相同接收端而丢弃的条数，达到最大值后保持饱和。 */
  [[nodiscard]] std::size_t reentrant() const noexcept {
    return reentrant_.load(std::memory_order_relaxed);
  }
  /** @brief 格式化或接收端抛出异常的条数，达到最大值后保持饱和。 */
  [[nodiscard]] std::size_t failures() const noexcept {
    return failures_.load(std::memory_order_relaxed);
  }

private:
  void deliver(void* context, void (*send)(void*, log_sink&)) noexcept;
  log_sink* sink_ = nullptr;
  log_level minimum_ = log_level::debug;
  std::atomic<std::size_t> reentrant_{0}, failures_{0};
};
} // namespace caors::diagnostics

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/vector.h"
#include "caors/diagnostics/trace.h"

#include <array>
#include <cstdint>
#include <mutex>
#include <span>

namespace caors::diagnostics {
/** @brief 显式逻辑追踪身份。父区间和跨域关联可为零，均由宿主传递。 */
struct trace_context {
  std::uint64_t trace{}, span{}, parent{}, correlation{};
};
/** @brief 同线程执行、逻辑寿命和瞬时标记分别记录。 */
enum class trace_kind { zone, span, instant };
/** @brief 一次捕获的身份，零表示未开启。 */
struct capture_id {
  std::uint64_t value{};
  explicit operator bool() const noexcept { return value != 0; }
  bool operator==(const capture_id&) const = default;
};
/** @brief 跨线程传递的结束凭据。只在原缓冲及原捕获期间有效。 */
struct span_token {
  capture_id session{};
  std::size_t index{};
  explicit operator bool() const noexcept { return bool(session); }
};
/** @brief 复制后独立于接收端及代码模块。未结束或跨捕获边界时 incomplete 为真。 */
struct captured_event {
  capture_id session{};
  trace_kind kind{};
  trace_context context{};
  std::chrono::steady_clock::time_point begin{}, end{};
  std::thread::id first_thread{}, last_thread{};
  std::array<char, 96> label{};
  std::size_t length{};
  bool incomplete{};
  [[nodiscard]] std::string_view name() const noexcept { return {label.data(), length}; }
};

/** @brief 固定容量捕获，生产者只尝试加锁。宿主负责在所有观测调用退出后析构。 */
class CAORS_API trace_buffer final : public trace_sink {
public:
  explicit trace_buffer(std::size_t capacity, memory_resource* resource = nullptr);
  /** @brief 开始新捕获，清空上一轮记录。已开启或身份耗尽时返回空。 */
  [[nodiscard]] capture_id start() noexcept;
  /** @brief 封存当前捕获。未结束的逻辑区间标记为不完整，旧凭据不得关闭新捕获。 */
  bool stop(capture_id session) noexcept;
  /** @brief 预留一条逻辑区间，名称超限、满载、过期或竞争时返回空。 */
  [[nodiscard]] span_token begin_span(capture_id session, std::string_view name,
                                      trace_context context = {}) noexcept;
  /** @brief 首次成功结束后拒绝重复结束。失败时原记录仍可在封存时报告不完整。 */
  bool end_span(span_token token) noexcept;
  /** @brief 记录不占持续时间的事件。 */
  bool instant(capture_id session, std::string_view name, trace_context context = {}) noexcept;
  /** @brief 复制指定会话的前缀并返回所需总条数，失效会话返回零。 */
  [[nodiscard]] std::size_t snapshot(capture_id session,
                                     std::span<captured_event> output) const noexcept;
  /** @brief 跨捕获累计的拒绝次数，含无效和迟到凭据。 */
  [[nodiscard]] std::size_t dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
  }

private:
  void write(const trace_event& event) override;
  span_token append(capture_id requested, trace_kind kind, std::string_view name,
                    trace_context context, const trace_event* zone) noexcept;
  mutable std::mutex mutex_;
  vector<captured_event> slots_;
  std::size_t used_{};
  capture_id session_{};
  bool active_{};
  std::chrono::steady_clock::time_point opened_{};
  std::atomic<std::size_t> dropped_{};
};
} // namespace caors::diagnostics

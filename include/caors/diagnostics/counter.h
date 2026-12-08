// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace caors::diagnostics {

/** @brief 单个计数器的读数。overflowed 表示累计值曾超过可表示的最大值。 */
struct counter_snapshot {
  std::uint64_t value;
  bool overflowed;
};

/** @brief 游戏侧累计事件次数。初值为零，支持多线程并发累加和读取，寿命由宿主管理。 */
class counter final {
public:
  /** @brief 累加增量；超过上限后读数保持饱和，恰好达到上限仍为精确值。 */
  void add(std::uint64_t amount = 1) noexcept {
    if (amount == 0)
      return;
    auto value = value_.load(std::memory_order_relaxed);
    for (;;) {
      if (amount > maximum - value) {
        // 计数单调递增，发现溢出后即使有其他写者推进计数也仍然成立。
        overflowed_.store(true, std::memory_order_relaxed);
        value_.store(maximum, std::memory_order_release);
        return;
      }
      if (value_.compare_exchange_weak(value, value + amount, std::memory_order_relaxed))
        return;
    }
  }

  /** @brief 读取本计数器的数值和溢出标记；分别读取多个计数器时不保证属于同一时刻。 */
  [[nodiscard]] counter_snapshot snapshot() const noexcept {
    const auto value = value_.load(std::memory_order_acquire);
    if (overflowed_.load(std::memory_order_relaxed))
      return {maximum, true};
    return {value, false};
  }

private:
  static constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
  std::atomic<std::uint64_t> value_{0};
  std::atomic<bool> overflowed_{false};
};

} // namespace caors::diagnostics

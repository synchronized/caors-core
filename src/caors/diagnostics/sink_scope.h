// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <atomic>
#include <cstddef>
#include <limits>

namespace caors::diagnostics::detail {
// 共享 Runtime 按接收端类型维护线程局部调用链；A → B → A 也能定位到最初的接收端。
template <typename Sink> struct sink_scope {
  inline static thread_local sink_scope* current = nullptr;
  const Sink* sink;
  sink_scope* previous;
  explicit sink_scope(const Sink& target) noexcept : sink(&target), previous(current) {
    current = this;
  }
  ~sink_scope() { current = previous; }
  static bool contains(const Sink& target) noexcept {
    for (auto* frame = current; frame; frame = frame->previous)
      if (frame->sink == &target)
        return true;
    return false;
  }
};

inline void count_drop(std::atomic<std::size_t>& count) noexcept {
  auto n = count.load(std::memory_order_relaxed);
  while (n != std::numeric_limits<std::size_t>::max() &&
         !count.compare_exchange_weak(n, n + 1, std::memory_order_relaxed)) {
  }
}

} // namespace caors::diagnostics::detail

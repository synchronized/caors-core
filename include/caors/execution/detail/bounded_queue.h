// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_ref.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <vector>

namespace caors::execution::detail {

// 普通提交和预留续体共用 FIFO。仅线程池提供唤醒条件变量。
class bounded_queue final {
public:
  using clock = std::chrono::steady_clock;
  bounded_queue(std::size_t capacity, std::size_t continuations, memory_resource& resource,
                std::condition_variable* wake = nullptr);
  ~bounded_queue();
  result<void, submit_error> try_post(work_item&& item) noexcept;
  result<continuation_permit, submit_error> reserve_continuation() noexcept;
  void close() noexcept;
  executor_state state() const noexcept;
  std::size_t poll_batch(std::size_t count, const clock::duration* budget) noexcept;
#if CAORS_HAS_BACKGROUND_THREADS
  void run_worker() noexcept;
#endif

private:
  struct slot {
    bounded_queue* owner{};
    slot* next{};
    work_item item;
    bool continuation{};
  };
  void publish(slot& entry, work_item& item) noexcept;
  void recycle(slot& entry) noexcept;
  static void finish_permit(void* token, work_item* item) noexcept;
  void execute_front(std::unique_lock<std::mutex>& lock) noexcept;
  void complete() noexcept;

  std::pmr::vector<slot> normal_slots_;
  std::pmr::vector<slot> continuation_slots_;
  slot* normal_free_{};
  slot* continuation_free_{};
  slot* head_{};
  slot* tail_{};
  std::size_t queued_{};
  std::size_t outstanding_{};
  mutable std::mutex mutex_;
  std::condition_variable* wake_;
  bool closed_{};
  bool polling_{};
};

} // namespace caors::execution::detail

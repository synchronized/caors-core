// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_lane.h"
#include "caors/execution/work_observer.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <forward_list>
#include <mutex>
#include <span>
#include <vector>

namespace caors::execution::detail {

// 普通提交和预留续体共用 FIFO。仅线程池提供唤醒条件变量。
class bounded_queue final {
  friend struct driver_state;
  friend struct lane_storage;

public:
  using clock = std::chrono::steady_clock;
  bounded_queue(executor_ref executor, std::size_t capacity, continuation_slots continuations,
                caors::memory::memory_resource& resource, std::condition_variable* wake = nullptr,
                executor_ref* serial = nullptr, bounded_queue* parent = nullptr);
  ~bounded_queue();
  void set_work_observer(work_observer* observer) noexcept;
  result<void, submit_error> try_post(work_item&& item) noexcept;
  result<continuation_permit, submit_error> reserve_continuation() noexcept;
  result<driver_slot, submit_error> reserve_driver(driver_callback&& callback) noexcept;
  result<executor_lane*, submit_error> create_lane(executor_lane_options options);
  void close() noexcept;
  executor_state state() const noexcept;
  std::size_t poll_batch(std::size_t count, const clock::duration* budget) noexcept;
#if CAORS_HAS_BACKGROUND_THREADS
  void run_worker() noexcept;
#endif

private:
  enum class serial_phase : unsigned char { unpublished, waiting, ready };
  struct slot {
    driver_state* driver{};
    bounded_queue* owner{};
    slot* next{};
    work_item item;
    bool continuation{};
    serial_phase phase{};
    unsigned char serial_users{};
  };
  struct continuation_slot : slot {
    continuation_permit backing;
  };
  void link_continuations(std::span<continuation_slot> slots) noexcept;
  result<slot*, submit_error> grow_continuations() noexcept;
  result<slot*, submit_error> take_locked(slot*& free) noexcept;
  result<slot*, submit_error> acquire(slot*& free) noexcept;
  result<void, submit_error> publish(slot& entry, work_item& item) noexcept;
  result<void, submit_error> publish_serial(slot& entry, work_item& item) noexcept;
  void run_serial_turn(slot& entry) noexcept;
  void release_serial_slot(slot& entry) noexcept;
  void append(slot& entry) noexcept;
  void recycle(slot& entry) noexcept;
  static void finish_permit(void* token, work_item* item) noexcept;
  void execute_front(std::unique_lock<std::mutex>& lock) noexcept;
  void complete() noexcept;

  executor_ref executor_;
  work_observer* observer_ = nullptr;
  std::pmr::vector<slot> normal_slots_;
  std::pmr::vector<continuation_slot> initial_slots_;
  std::pmr::forward_list<std::array<continuation_slot, 16>> extra_blocks_;
  std::mutex growth_mutex_;
  const bool allow_growth_;
  slot* normal_free_{};
  slot* continuation_free_{};
  slot* head_{};
  slot* tail_{};
  std::size_t queued_{};
  std::size_t outstanding_{};
  std::mutex local_mutex_;
  std::mutex& mutex_;
  bounded_queue* parent_{};
  bounded_queue* next_lane_ = this;
  bounded_queue* selected_ = this;
  lane_storage* owned_lanes_{};
  std::size_t weight_ = 1, credit_ = 1, max_concurrency_ = static_cast<std::size_t>(-1);
  std::size_t in_flight_{}, snapshot_{};
  bool outstanding_locked() const noexcept;
  bounded_queue* select_lane(bool snapshot) noexcept;
  void run_lane(bounded_queue& lane, std::unique_lock<std::mutex>& lock) noexcept;
  std::condition_variable* wake_;
  executor_ref* serial_;
  bool closed_{};
  bool polling_{};
};

} // namespace caors::execution::detail

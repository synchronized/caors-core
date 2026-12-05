// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/executor_ref.h"

#include <chrono>
#include <mutex>
#include <vector>

namespace caors::execution {

/** @brief 接受新工作、仅排空已接纳工作、全部结束。 */
enum class executor_state { accepting, draining, stopped };

/** @brief 多生产者、单轮询者的有界执行器。宿主在销毁前应驱动完队列并释放全部许可。 */
class CAORS_API manual_executor final {
public:
  /** @brief 构造时分别预分配普通任务和续体席位。资源须活过执行器；容量可为零。 */
  manual_executor(std::size_t queue_capacity, std::size_t continuation_capacity,
                  memory_resource& resource = base::default_resource());
  ~manual_executor();

  /** @brief 接纳普通任务，队列满或已关闭时保留 item。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept;
  /** @brief 成功后即使执行器关闭，仍能使用该席位投递一个续体。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() noexcept;
  /** @brief 拒绝新的任务和许可，既有任务继续由宿主轮询。可重复关闭。 */
  void close() noexcept;
  /** @brief 线程安全的瞬时状态。停止表示已关闭且队列、在途工作和许可均已排空。 */
  [[nodiscard]] executor_state state() const noexcept;
  /** @brief 执行开始时已排队的任务。并发或重入轮询返回零。 */
  std::size_t poll() noexcept;
  /** @brief 按 FIFO 顺序最多执行本轮快照中的 count 个任务。 */
  std::size_t poll_n(std::size_t count) noexcept;
  /** @brief 在每个任务开始前检查软时间预算，正在运行的任务执行到结束。 */
  std::size_t poll_for(std::chrono::steady_clock::duration budget) noexcept;

private:
  struct slot {
    manual_executor* owner{};
    slot* next{};
    work_item item;
    bool continuation{};
  };
  using clock = std::chrono::steady_clock;
  void publish(slot& entry, work_item& item) noexcept;
  void recycle(slot& entry) noexcept;
  static void finish_permit(void* token, work_item* item) noexcept;
  std::size_t poll_batch(std::size_t count, const clock::duration* budget) noexcept;

  std::pmr::vector<slot> normal_slots_;
  std::pmr::vector<slot> continuation_slots_;
  slot* normal_free_{};
  slot* continuation_free_{};
  slot* head_{};
  slot* tail_{};
  std::size_t queued_{};
  std::size_t outstanding_{};
  mutable std::mutex mutex_;
  bool closed_{};
  bool polling_{};
};

} // namespace caors::execution

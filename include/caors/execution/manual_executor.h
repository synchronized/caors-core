// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_lane.h"
#include "caors/execution/work_observer.h"
#include "caors/memory/default_resource.h"

#include <chrono>

namespace caors::execution {

/** @brief 多生产者、单轮询者的有界执行器。宿主在销毁前应驱动完队列并释放全部许可。 */
class CAORS_API manual_executor final {
public:
  /** @brief 普通队列容量固定，续体默认按需增长。资源须活过执行器。 */
  explicit manual_executor(std::size_t queue_capacity) : manual_executor(queue_capacity, {}) {}
  /** @brief 指定续体容量策略。显式传入整数时限制为固定容量。 */
  manual_executor(std::size_t queue_capacity, continuation_slots continuation_capacity,
                  caors::memory::memory_resource& resource = memory::default_resource());
  ~manual_executor();
  /** @brief 静止期借用观察器，传 nullptr 注销。观察器及其代码须活过所有在途工作。 */
  void set_work_observer(work_observer* observer) noexcept;

  /** @brief 接纳普通任务，队列满或已关闭时保留 item。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept;
  /** @brief 成功后即使执行器关闭，仍能使用该席位投递一个续体。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() noexcept;
  /** @brief 预留一个可重复唤醒的席位，空闲期间也计入排空。失败保留回调。 */
  [[nodiscard]] result<driver_slot, submit_error>
  reserve_driver(driver_callback&& callback) noexcept;
  /** @brief 在当前执行器中创建独立容量的逻辑队列，返回宿主持有的稳定地址。 */
  [[nodiscard]] result<executor_lane*, submit_error> create_lane(executor_lane_options options);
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
  struct queue_deleter {
    memory::memory_resource* resource;
    void operator()(detail::bounded_queue* queue) const noexcept;
  };
  std::unique_ptr<detail::bounded_queue, queue_deleter> queue_;
};

} // namespace caors::execution

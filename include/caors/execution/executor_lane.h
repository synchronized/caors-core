// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/driver.h"

namespace caors::execution {
namespace detail {
struct lane_storage;
}
/** @brief 逻辑执行队列的独立容量、在途工作上限及加权轮转机会。 */
struct executor_lane_options {
  std::size_t queue_capacity = 1;
  continuation_slots continuation_capacity{};
  std::size_t max_concurrency = 1;
  std::size_t weight = 1;
};
/** @brief 借用宿主拥有的稳定 Lane，寿命至线程池或手动执行器销毁。 */
class CAORS_API executor_lane final {
  friend struct detail::lane_storage;

public:
  executor_lane(const executor_lane&) = delete;
  executor_lane& operator=(const executor_lane&) = delete;
  /** @brief 尝试入队；队满或关闭时保留任务。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept;
  /** @brief 在本 Lane 预留一个单次续体席位。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() noexcept;
  /** @brief 在本 Lane 预留可重复唤醒的驱动席位。 */
  [[nodiscard]] result<driver_slot, submit_error>
  reserve_driver(driver_callback&& callback) noexcept;
  /** @brief 关闭本 Lane，已预留和已入队的工作继续兑现。 */
  void close() noexcept;
  /** @brief 查询本 Lane 的接纳与排空状态。 */
  executor_state state() const noexcept;

private:
  explicit executor_lane(detail::bounded_queue& queue) noexcept : queue_(&queue) {}
  detail::bounded_queue* queue_;
};
} // namespace caors::execution

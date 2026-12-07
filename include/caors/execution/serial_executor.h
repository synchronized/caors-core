// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/detail/bounded_queue.h"
#include "caors/memory/default_resource.h"

namespace caors::execution {

/** @brief 在借用的执行器上按发布顺序逐个执行任务。多个生产者可并发投递，线程归属由底层决定。 */
class CAORS_API serial_executor final {
public:
  /** @brief 本地普通队列容量固定，续体默认按需增长。底层、资源须活过本对象，宿主须在销毁前排空。 */
  serial_executor(executor_ref backend, std::size_t queue_capacity,
                  continuation_slots continuation_capacity = {},
                  caors::memory::memory_resource& resource = memory::default_resource());
  ~serial_executor();
  /** @brief 静止期借用观察器，传 nullptr 注销。观察器及其代码须活过所有在途工作。 */
  void set_work_observer(work_observer* observer) noexcept;

  /** @brief 本地或底层已满或关闭时返回相应错误，原任务仍可重试。 */
  [[nodiscard]] result<void, submit_error> try_post(work_item&& item) noexcept;
  /** @brief 同时预留本地与底层席位，成功后两层关闭仍可兑现一次。 */
  [[nodiscard]] result<continuation_permit, submit_error> reserve_continuation() noexcept;
  /** @brief 停止本执行器接纳新工作，由底层继续驱动已接纳任务。 */
  void close() noexcept;
  /** @brief 查询本执行器的接纳与排空状态。 */
  [[nodiscard]] executor_state state() const noexcept;

private:
  executor_ref backend_;
  detail::bounded_queue queue_;
};

} // namespace caors::execution

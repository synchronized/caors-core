// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_ref.h"
#include "caors/memory/resource/default_resource.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace caors::execution {

class timer_service;

/** @brief 单次定时任务的取消凭据，可复制，仅在原服务存活期间使用。 */
class timer_handle final {
public:
  timer_handle() noexcept = default;

private:
  friend class timer_service;
  timer_handle(const timer_service* owner, std::uint64_t id) noexcept : owner_(owner), id_(id) {}
  const timer_service* owner_{};
  std::uint64_t id_{};
};

/** @brief 将到期任务排入指定执行器。原生后台线程自动推进，单线程 Web 由宿主轮询。 */
class CAORS_API timer_service final {
public:
  using clock = std::chrono::steady_clock; ///< 用单调时钟表示绝对截止时间。

  /** @brief 预分配 capacity 个定时任务席位。资源须活过服务。 */
  explicit timer_service(std::size_t capacity,
                         caors::memory::memory_resource& resource = memory::default_resource());
  timer_service(const timer_service&) = delete;
  timer_service& operator=(const timer_service&) = delete;
  /** @brief 关闭并等待内部线程退出。销毁前须结束外部并发访问。 */
  ~timer_service();

  /** @brief 预留目标执行器的续体席位，到期时投递一次。失败时调用方保有 item。
   * 目标执行器及适配代码须活过定时任务的取消或投递，已投递任务由目标负责排空。 */
  [[nodiscard]] result<timer_handle, submit_error>
  schedule_at(clock::time_point deadline, executor_ref target, work_item&& item) noexcept;
  /** @brief 取消或关闭时使用同一许可投递 on_cancel，到期时投递 item。失败时保留两者。 */
  [[nodiscard]] result<timer_handle, submit_error> schedule_at(clock::time_point deadline,
                                                               executor_ref target,
                                                               work_item&& item,
                                                               work_item&& on_cancel) noexcept;
  /** @brief 取消尚未被取走的任务。成功时用许可投递已设置的取消回调，否则直接归还许可。 */
  [[nodiscard]] bool cancel(timer_handle handle) noexcept;
  /** @brief 按调用时的时钟最多投递 limit 个已到期任务，返回本次投递数。 */
  std::size_t poll(std::size_t limit = (std::numeric_limits<std::size_t>::max)()) noexcept;
  /** @brief 停止接纳并取消仍待调度的任务。已被取走的到期任务继续投递。 */
  void close() noexcept;

private:
  struct impl;
  impl* impl_;
};

} // namespace caors::execution

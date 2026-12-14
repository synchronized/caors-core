// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/executor_ref.h"

namespace caors::execution {
namespace detail {
struct driver_state;
}
/** @brief 一轮有限工作返回后的动作。again 重新排队，idle 等待唤醒，stop 释放席位。 */
enum class driver_action { idle, again, stop };
/** @brief 每个席位同一时间最多执行一次该回调。 */
using driver_callback = caors::unique_function<driver_action() noexcept>;

/** @brief 独占持续驱动席位。底层执行器和回调代码须活过席位及在途轮次。 */
class CAORS_API driver_slot {
  friend class detail::bounded_queue;

public:
  driver_slot() noexcept = default;
  driver_slot(driver_slot&&) noexcept = default;
  driver_slot& operator=(driver_slot&& other) noexcept;
  ~driver_slot();
  /** @brief 合并排队及运行期间的唤醒，已停止时返回 false。可与 stop 并发。 */
  bool request_schedule() const noexcept;
  /** @brief 请求停止，已在执行的回调自行返回。可重入、可重复调用。 */
  void stop() const noexcept;

private:
  explicit driver_slot(std::shared_ptr<detail::driver_state> state) noexcept
      : state_(std::move(state)) {}
  std::shared_ptr<detail::driver_state> state_;
};

/** @brief 借用支持持续轮次的执行器，基础 executor_ref 可以独立使用。 */
class driver_executor_ref {
public:
  template <class E>
    requires(!std::same_as<E, driver_executor_ref>) && requires(E& e, driver_callback&& cb) {
      {
        e.reserve_driver(std::move(cb))
      } noexcept -> std::same_as<result<driver_slot, submit_error>>;
    }
  explicit driver_executor_ref(E& e) noexcept
      : object_(std::addressof(e)), reserve_([](void* ptr, driver_callback&& cb) noexcept {
          return static_cast<E*>(ptr)->reserve_driver(std::move(cb));
        }) {}
  /** @brief 成功后接管持久回调，席位初始空闲；失败保留回调。 */
  result<driver_slot, submit_error> reserve_driver(driver_callback&& cb) const noexcept {
    return reserve_(object_, std::move(cb));
  }

private:
  void* object_;
  result<driver_slot, submit_error> (*reserve_)(void*, driver_callback&&) noexcept;
};
} // namespace caors::execution

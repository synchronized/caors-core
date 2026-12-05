// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"

namespace caors::async {

/** @brief 可复制的多等待者句柄。每个等待者回到各自的执行器，非 void 结果由共享只读指针保活。 */
template <class T> class shared_operation {
  template <class U>
  friend result<completion_pair<U>, execution::submit_error> make_completion(scope&);
  explicit shared_operation(std::shared_ptr<detail::operation_state<T>> state)
      : state_(std::move(state)) {}

public:
  /** @brief 是否已经取得唯一终态。 */
  bool ready() const noexcept { return state_ && state_->ready.load(std::memory_order_acquire); }
  /** @brief 等待共享结果。挂起时取消当前任务，只撤回本次等待并在原执行器上报告取消。 */
  auto operator co_await() const noexcept { return detail::result_awaiter<T, true>{state_}; }

private:
  std::shared_ptr<detail::operation_state<T>> state_;
};

/** @brief 外部生产者的唯一完成权。可竞争报告终态，放弃生产者会以取消结束。 */
template <class T> class completion_source {
  template <class U>
  friend result<completion_pair<U>, execution::submit_error> make_completion(scope&);
  explicit completion_source(std::shared_ptr<detail::operation_state<T>> state)
      : state_(std::move(state)) {}

public:
  completion_source(completion_source&&) noexcept = default;
  ~completion_source() { (void)try_set_cancelled(); }
  /** @brief 确认外部操作已取消。已存在终态时返回 false。 */
  bool try_set_cancelled() const noexcept {
    auto state = claim();
    if (!state)
      return false;
    state->cancelled = true;
    state->publish();
    return true;
  }
  /** @brief 报告非空异常，成功时由等待读取方观察。 */
  bool try_set_exception(std::exception_ptr error) const noexcept {
    if (!error)
      return false;
    auto state = claim();
    if (!state)
      return false;
    state->error = std::move(error);
    state->publish();
    return true;
  }
  /** @brief 完成无返回值的外部操作。 */
  bool try_set_value() const noexcept
    requires std::is_void_v<T>
  {
    auto state = claim();
    if (!state)
      return false;
    state->publish();
    return true;
  }
  /** @brief 完成带值的外部操作，由获胜生产者构造共享结果。 */
  template <class U>
  bool try_set_value(U&& v) const noexcept
    requires(!std::is_void_v<T> && std::is_constructible_v<T, U>)
  {
    auto state = claim();
    if (!state)
      return false;
    state->store_value(std::forward<U>(v));
    state->publish();
    return true;
  }

private:
  std::shared_ptr<detail::operation_state<T>> claim() const noexcept {
    if (!state_ || state_->claimed.exchange(true))
      return {};
    return state_;
  }
  std::shared_ptr<detail::operation_state<T>> state_;
};

/** @brief 将外部生产者计入指定作用域及其祖先，报告终态后归还活动席位。 */
template <class T>
result<completion_pair<T>, execution::submit_error> make_completion(scope& owner) {
  auto state = detail::operation_state<T>::create(owner, false);
  if (!state)
    return unexpected{state.error()};
  completion_source<T> producer{*state};
  shared_operation<T> consumer{std::move(*state)};
  return completion_pair<T>{std::move(producer), std::move(consumer)};
}
/** @brief 在运行时的根作用域登记外部生产者。 */
template <class T>
result<completion_pair<T>, execution::submit_error> make_completion(async_runtime& runtime) {
  return make_completion<T>(runtime.root_scope());
}
} // namespace caors::async

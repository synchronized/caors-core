// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"

namespace caors {

namespace detail {
struct shared_access;
}

/** @brief 可复制的多等待者句柄。每个等待者回到各自的执行器，非 void 结果由共享只读指针保活。 */
template <class T> class shared_operation {
  friend struct detail::shared_access;
  template <class U> friend result<completion_pair<U>, caors::submit_error> make_completion(scope&);
  explicit shared_operation(std::shared_ptr<detail::operation_state<T>> state)
      : state_(std::move(state)) {}

public:
  /** @brief 是否已经取得唯一终态。 */
  bool ready() const noexcept { return state_ && state_->ready.load(std::memory_order_acquire); }
  /** @brief 非抛出读取，非 void 值由共享只读指针保活。可重复观察。 */
  [[nodiscard]] auto try_get() const noexcept { return detail::read_outcome<T, true>(state_); }
  /** @brief 非抛出等待，撤回仅影响本次观察。 */
  [[nodiscard]] auto observe() const noexcept { return detail::observation<T, true, true>{state_}; }
  /** @brief 等待共享结果。挂起时取消当前任务，只撤回本次等待并在原执行器上报告取消。 */
  auto operator co_await() const noexcept { return detail::result_awaiter<T, true>{state_}; }

private:
  std::shared_ptr<detail::operation_state<T>> state_;
};

template <class T> class unique_operation;
template <class T>
using unique_completion_pair = std::pair<completion_source<T>, unique_operation<T>>;

/** @brief 外部结果的唯一观察权。放弃或撤回不终止生产者。 */
template <class T> class unique_operation {
  template <class U>
  friend result<unique_completion_pair<U>, submit_error> make_unique_completion(scope&);
  explicit unique_operation(std::shared_ptr<detail::operation_state<T>> state) noexcept
      : state_(std::move(state)) {}

public:
  unique_operation(unique_operation&&) noexcept = default;
  unique_operation& operator=(unique_operation&&) noexcept = default;
  /** @brief 生产者已发布终态且句柄尚未消费。 */
  [[nodiscard]] bool ready() const noexcept {
    return state_ && state_->ready.load(std::memory_order_acquire);
  }
  /** @brief 非抛出读取。pending 保留观察权，其余终态消费一次。 */
  [[nodiscard]] async_outcome<T> try_get() && noexcept { return detail::take_outcome(state_); }
  /** @brief 移交唯一观察权。取消等待后不再交付，生产者仍须报告实际终态。 */
  [[nodiscard]] auto observe() && noexcept {
    return detail::observation<T, false, true>{std::move(state_)};
  }

private:
  std::shared_ptr<detail::operation_state<T>> state_;
};

/** @brief 外部生产者的唯一完成权。等待者撤回不消耗完成权。
 * 可并发竞争报告终态，移动或析构前须结束并发访问。持有至外部工作实际结束，析构兜底报告取消。 */
template <class T> class completion_source {
  template <class U> friend result<completion_pair<U>, caors::submit_error> make_completion(scope&);
  template <class U>
  friend result<unique_completion_pair<U>, submit_error> make_unique_completion(scope&);
  explicit completion_source(std::shared_ptr<detail::operation_state<T>> state)
      : state_(std::move(state)) {}

public:
  completion_source(completion_source&& other) noexcept : state_(std::move(other.state_)) {}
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
  /** @brief 报告异常。空异常指针返回 false，保留完成权。 */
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
  /** @brief 仅取得完成权的调用才构造结果。
   * @return 取得完成权时返回 true。启用异常时，构造失败会发布异常，仍返回 true。 */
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
    // 只有胜者访问状态，发布后生产者不再保活无人领取的凭证。
    if (claimed_.test_and_set())
      return {};
    return std::move(state_);
  }
  mutable std::atomic_flag claimed_{};
  mutable std::shared_ptr<detail::operation_state<T>> state_;
};

/** @brief 将外部生产者计入指定作用域及其祖先，报告终态后归还活动席位。 */
template <class T> result<completion_pair<T>, caors::submit_error> make_completion(scope& owner) {
  auto state = detail::operation_state<T>::create(owner, false);
  if (!state)
    return unexpected{state.error()};
  completion_source<T> producer{*state};
  shared_operation<T> consumer{std::move(*state)};
  return completion_pair<T>{std::move(producer), std::move(consumer)};
}
/** @brief 在运行时的根作用域登记外部生产者。 */
template <class T>
result<completion_pair<T>, caors::submit_error> make_completion(async_runtime& runtime) {
  return make_completion<T>(runtime.root_scope());
}
/** @brief 在作用域登记外部操作。唯一结果须为 void 或可无异常移动。 */
template <class T = void>
result<unique_completion_pair<T>, submit_error> make_unique_completion(scope& owner) {
  static_assert(std::is_void_v<T> || std::is_nothrow_move_constructible_v<T>);
  auto state = detail::operation_state<T>::create(owner, false);
  if (!state)
    return unexpected{state.error()};
  completion_source<T> producer{*state};
  unique_operation<T> consumer{std::move(*state)};
  return unique_completion_pair<T>{std::move(producer), std::move(consumer)};
}

/** @brief 在根作用域登记单消费者外部操作。 */
template <class T = void>
result<unique_completion_pair<T>, submit_error> make_unique_completion(async_runtime& runtime) {
  return make_unique_completion<T>(runtime.root_scope());
}
} // namespace caors

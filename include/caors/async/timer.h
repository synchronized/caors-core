// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"
#include "caors/execution/timer_service.h"

namespace caors {

/** @brief 操作超过截止时间，且被限时的协程已经结束清理。 */
class operation_timed_out : public std::exception {
public:
  const char* what() const noexcept override { return "CAORS operation timed out"; }
};

namespace detail {
using timer_clock = caors::timer_service::clock;

inline timer_clock::time_point deadline_after(timer_clock::duration delay) noexcept {
  const auto now = timer_clock::now();
  if (delay <= timer_clock::duration::zero())
    return now;
  const auto last = (timer_clock::time_point::max)();
  return now > last - delay ? last : now + delay;
}

struct timer_environment : std::suspend_never {
  promise_base* promise{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
    promise = &detail::frame_promise(h);
    return false;
  }
  promise_base& await_resume() const noexcept { return *promise; }
};

enum class timer_outcome { pending, expired, cancelled, completed };

class task_timer {
public:
  task_timer(promise_base& p, timer_clock::time_point deadline, std::stop_source* child = nullptr)
      : service_(p.runtime->timers()), child_(child) {
    if (!service_) {
      rejection_ = submit_error::invalid;
      return;
    }
    auto handle = service_->schedule_at(
        deadline, *p.executor, work_item{[this]() noexcept { deliver(timer_outcome::expired); }},
        work_item{[this]() noexcept { deliver(timer_outcome::cancelled); }});
    if (!handle)
      rejection_ = handle.error();
    else
      handle_ = *handle;
  }

  std::optional<submit_error> rejection() const noexcept { return rejection_; }

  void cancel() noexcept {
    decide(timer_outcome::cancelled);
    (void)service_->cancel(handle_);
  }

  void finish(timer_clock::time_point deadline) noexcept {
    decide(timer_clock::now() >= deadline ? timer_outcome::expired : timer_outcome::completed);
    (void)service_->cancel(handle_);
  }

  timer_outcome outcome() const noexcept { return outcome_.load(); }

  bool wait(frame continuation) noexcept {
    std::lock_guard lock{mutex_};
    if (delivered_)
      return false;
    continuation_ = continuation;
    return true;
  }

private:
  void decide(timer_outcome result) noexcept {
    auto expected = timer_outcome::pending;
    if (outcome_.compare_exchange_strong(expected, result) && child_ &&
        result != timer_outcome::completed)
      child_->request_stop();
  }

  void deliver(timer_outcome result) noexcept {
    decide(result);
    frame next;
    {
      std::lock_guard lock{mutex_};
      delivered_ = true;
      next = continuation_;
    }
    // 定时服务已将此回调排入原执行器。恢复后本对象可能随协程帧释放。
    if (next.handle)
      resume(next);
  }

  caors::timer_service* service_;
  std::stop_source* child_;
  caors::timer_handle handle_;
  std::optional<submit_error> rejection_;
  std::atomic<timer_outcome> outcome_{timer_outcome::pending};
  std::mutex mutex_;
  bool delivered_{};
  frame continuation_{};
};

struct timer_wait : std::suspend_always {
  task_timer& timer;
  template <class P> bool await_suspend(std::coroutine_handle<P> h) const noexcept {
    return timer.wait({h, &detail::frame_promise(h)});
  }
};
struct cancel_timer {
  task_timer& timer;
  void operator()() const noexcept { timer.cancel(); }
};
[[noreturn]] inline void raise_timer_rejection(submit_error reason) {
  if (reason == submit_error::invalid)
    raise(std::logic_error{"async runtime has no timer service"});
  raise(std::runtime_error{"cannot schedule async timer"});
}

template <bool Observe, class T>
using timed_result = std::conditional_t<Observe, async_outcome<T>, T>;

template <bool Observe>
task<timed_result<Observe, void>> wait_until(timer_clock::time_point deadline) {
  auto& p = co_await timer_environment{};
  if (p.token.stop_requested()) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::cancelled}};
    else
      raise(operation_cancelled{});
  }
  if (deadline > timer_clock::now()) {
    task_timer timer{p, deadline};
    if (auto reason = timer.rejection()) {
      if constexpr (Observe)
        co_return unexpected{operation_failure{operation_errc::timer_rejected, {}, reason}};
      else
        raise_timer_rejection(*reason);
    }
    std::stop_callback cancel{p.token, cancel_timer{timer}};
    co_await timer_wait{{}, timer};
    if (timer.outcome() == timer_outcome::cancelled) {
      if constexpr (Observe)
        co_return unexpected{operation_failure{operation_errc::cancelled}};
      else
        raise(operation_cancelled{});
    }
  }
  if constexpr (Observe)
    co_return async_outcome<void>{};
}

template <bool Observe, class T>
task<timed_result<Observe, T>> run_timed(task<T> input, timer_clock::duration delay) {
  auto& p = co_await timer_environment{};
  if (p.token.stop_requested()) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::cancelled}};
    else
      raise(operation_cancelled{});
  }
  if (delay <= timer_clock::duration::zero()) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::timed_out}};
    else
      raise(operation_timed_out{});
  }
  const auto deadline = deadline_after(delay);
  std::stop_source child;
  task_timer timer{p, deadline, &child};
  if (auto reason = timer.rejection()) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::timer_rejected, {}, reason}};
    else
      raise_timer_rejection(*reason);
  }
  std::stop_callback cancel{p.token, detail::cancel_timer{timer}};
  // 只替换本层包装协程的令牌，子任务自然继承；调用方和同级任务仍使用原令牌。
  p.token = child.get_token();
  std::optional<std::conditional_t<std::is_void_v<T>, std::monostate, T>> value;
  std::exception_ptr error;
  [[maybe_unused]] bool child_cancelled = false;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if (!p.token.stop_requested()) {
      if constexpr (std::is_void_v<T>)
        co_await std::move(input);
      else
        value.emplace(co_await std::move(input));
    }
#if CAORS_HAS_EXCEPTIONS
  } catch (const operation_cancelled&) {
    error = std::current_exception();
    child_cancelled = true;
  } catch (...) {
    error = std::current_exception();
  }
#endif
  timer.finish(deadline);
  co_await detail::timer_wait{{}, timer};
  if (timer.outcome() == timer_outcome::expired) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::timed_out}};
    else
      raise(operation_timed_out{});
  }
  if (timer.outcome() == timer_outcome::cancelled) {
    if constexpr (Observe)
      co_return unexpected{operation_failure{operation_errc::cancelled}};
    else
      raise(operation_cancelled{});
  }
  if (error) {
    if constexpr (Observe) {
      if (child_cancelled)
        co_return unexpected{operation_failure{operation_errc::cancelled}};
      co_return unexpected{operation_failure{operation_errc::exception, error}};
    } else
      std::rethrow_exception(error);
  }
  if constexpr (!std::is_void_v<T>)
    co_return std::move(*value);
  else if constexpr (Observe)
    co_return async_outcome<void>{};
}
} // namespace detail

/** @brief 等到单调时钟的截止时间。请求取消或定时服务关闭时报告 operation_cancelled。 */
inline task<void> sleep_until(timer_service::clock::time_point deadline) {
  return detail::wait_until<false>(deadline);
}

/** @brief 从协程开始执行时计算相对时长，非正时长可立即完成。 */
inline task<void> sleep_for(timer_service::clock::duration delay) {
  co_await sleep_until(detail::deadline_after(delay));
}

/** @brief 限制子任务的执行时长，超时请求协作取消，等子任务及定时回调清理后报告超时。 */
template <class T> task<T> with_timeout(task<T> input, timer_service::clock::duration delay) {
  return detail::run_timed<false>(std::move(input), delay);
}

/** @brief 等待截止时间，以结果返回正常取消或定时接纳失败。 */
[[nodiscard]] inline task<async_outcome<void>>
try_sleep_until(timer_service::clock::time_point deadline) {
  return detail::wait_until<true>(deadline);
}

/** @brief 从首次执行计算相对时长，以结果返回等待终态。 */
[[nodiscard]] inline task<async_outcome<void>> try_sleep_for(timer_service::clock::duration delay) {
  co_return co_await try_sleep_until(detail::deadline_after(delay));
}

/** @brief 子任务实际结束后返回终态。业务结果不展开，值须可无异常移动。 */
template <class T>
[[nodiscard]] task<async_outcome<T>> try_with_timeout(task<T> input,
                                                      timer_service::clock::duration delay) {
  static_assert(std::is_void_v<T> || std::is_nothrow_move_constructible_v<T>);
  return detail::run_timed<true>(std::move(input), delay);
}
} // namespace caors

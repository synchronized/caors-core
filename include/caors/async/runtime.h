// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/task.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace caors::async {

/** @brief 操作已确认取消，读取结果时抛出。 */
class operation_cancelled : public std::exception {
public:
  const char* what() const noexcept override { return "CAORS operation cancelled"; }
};

namespace detail {
template <class E> [[noreturn]] inline void raise(E error) {
#if CAORS_HAS_EXCEPTIONS
  throw error;
#else
  CAORS_FATAL(error.what());
#endif
}
template <class T> struct operation_state;
template <class T, bool Shared> struct result_awaiter;
}
template <class T> class join_handle;
template <class T> class completion_source;
template <class T> class shared_operation;
template <class T> using completion_pair = std::pair<completion_source<T>, shared_operation<T>>;
template <class T = void>
result<completion_pair<T>, execution::submit_error> make_completion(async_runtime&);

/** @brief 运行时配置。资源须活过所有操作和结果句柄；回调处理无人观察的失败。 */
struct runtime_options {
  memory_resource& resource = base::default_resource();
  std::size_t max_active_operations = (std::numeric_limits<std::size_t>::max)();
  void (*on_unhandled_error)(std::exception_ptr) noexcept = [](std::exception_ptr) noexcept {
    std::terminate();
  };
};

/** @brief 根任务的结构化所有者，可关闭接纳并请求协作取消。宿主须驱动关联执行器至排空。 */
class scope final {
public:
  scope(const scope&) = delete;
  scope& operator=(const scope&) = delete;
  /** @brief 启动一个根任务，接纳失败时保留传入的任务。 */
  template <class T>
  result<join_handle<T>, execution::submit_error> spawn(task<T>&& input,
                                                        execution::executor_ref target);
  /** @brief 关闭新接纳，已接纳任务仍可完成。 */
  void close() noexcept {
    std::lock_guard lock{mutex_};
    closed_ = true;
  }
  /** @brief 请求取消所有属于此 scope 的任务。尚未开始执行的任务将跳过协程体。 */
  void request_cancel() noexcept { stop_.request_stop(); }
  /** @brief 返回尚未完成清理的根任务和外部生产者数。 */
  std::size_t active_operations() const noexcept {
    std::lock_guard lock{mutex_};
    return active_;
  }
  /** @brief 查询所有操作是否已经清理。 */
  bool empty() const noexcept { return active_operations() == 0; }

private:
  friend class async_runtime;
  template <class> friend struct detail::operation_state;
  template <class, bool> friend struct detail::result_awaiter;
  scope(async_runtime& runtime, runtime_options options) : runtime_(runtime), options_(options) {}
  result<void, execution::submit_error> acquire() noexcept {
    std::lock_guard lock{mutex_};
    if (closed_)
      return unexpected{execution::submit_error::closed};
    if (active_ == options_.max_active_operations)
      return unexpected{execution::submit_error::full};
    ++active_;
    return {};
  }
  void release() noexcept {
    std::lock_guard lock{mutex_};
    --active_;
  }
  async_runtime& runtime_;
  runtime_options options_;
  mutable std::mutex mutex_;
  std::stop_source stop_;
  std::size_t active_{};
  bool closed_{};
};

/** @brief 显式异步运行时，借用执行器。析构前须停止并发访问并排空自己的操作。 */
class async_runtime final {
public:
  explicit async_runtime(runtime_options options = {}) : root_(*this, options) {}
  ~async_runtime() {
    if (!drained())
      CAORS_FATAL("async runtime destroyed with active operations");
  }
  /** @brief 取得本运行时的根作用域。 */
  scope& root_scope() noexcept { return root_; }
  void close() noexcept { root_.close(); }
  void request_cancel() noexcept { root_.request_cancel(); }
  bool drained() const noexcept { return root_.empty(); }
  std::size_t active_operations() const noexcept { return root_.active_operations(); }

private:
  scope root_;
};

namespace detail {
struct waiter {
  execution::continuation_permit permit;
  frame continuation;
  void notify() noexcept {
    if (!permit.try_post(work_item{[next = continuation]() noexcept { resume(next); }}))
      CAORS_FATAL("invalid async continuation permit");
  }
};

template <class T> struct operation_state {
  using value_type = std::conditional_t<std::is_void_v<T>, std::monostate, T>;
  static result<std::shared_ptr<operation_state>, execution::submit_error>
  create(scope& owner, bool cancellable) {
    auto admitted = owner.acquire();
    if (!admitted)
      return unexpected{admitted.error()};
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      auto state = std::allocate_shared<operation_state>(
          std::pmr::polymorphic_allocator<operation_state>{&owner.options_.resource}, owner);
      if (cancellable) {
        state->stop = std::stop_source{};
        state->parent_stop.emplace(owner.stop_.get_token(), propagate_stop{state->stop});
      }
      return state;
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      owner.release();
      throw;
    }
#endif
  }
  explicit operation_state(scope& owner)
      : home(owner), runtime_token(owner.stop_.get_token()),
        on_error(owner.options_.on_unhandled_error), waiters(&owner.options_.resource) {}
  ~operation_state() {
    if (error && !observed && on_error)
      on_error(error);
  }
  scope& home;
  // 保留根停止状态的身份，即使后来有运行时复用同一地址也不会误认已完成的结果。
  std::stop_token runtime_token;
  void (*on_error)(std::exception_ptr) noexcept;
  std::mutex mutex;
  std::pmr::vector<waiter> waiters;
  std::optional<value_type> value;
  std::exception_ptr error;
  std::atomic<bool> claimed{}, ready{}, observed{};
  struct propagate_stop {
    std::stop_source child;
    void operator()() noexcept { child.request_stop(); }
  };
  std::stop_source stop{std::nostopstate};
  std::optional<std::stop_callback<propagate_stop>> parent_stop;
  bool cancelled{};
  void publish() noexcept {
    {
      std::pmr::vector<waiter> notify{&home.options_.resource};
      {
        std::lock_guard lock{mutex};
        notify.swap(waiters);
        ready.store(true, std::memory_order_release);
      }
      for (auto& entry : notify)
        entry.notify();
    }
    home.release();
  }
  template <class U> void store_value(U&& v) noexcept {
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      value.emplace(std::forward<U>(v));
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      error = std::current_exception();
    }
#endif
  }
  static void finish(frame root, bool skip) noexcept {
    auto& p = static_cast<typename task<T>::promise_type&>(*root.promise);
    auto state = std::static_pointer_cast<operation_state>(std::move(p.operation));
    state->cancelled = skip;
    state->error = p.error;
#if CAORS_HAS_EXCEPTIONS
    if (p.error) {
      try {
        std::rethrow_exception(p.error);
      } catch (const operation_cancelled&) {
        state->cancelled = true;
        state->error = {};
      } catch (...) {
      }
    }
#endif
    if constexpr (!std::is_void_v<T>)
      if (!skip && !p.error)
        state->store_value(std::move(*p.value));
    root.handle.destroy();
    state->publish();
  }
  void check() {
    if (!ready.load(std::memory_order_acquire))
      raise(std::logic_error{"operation is pending"});
    observed = true;
    if (error)
      std::rethrow_exception(error);
    if (cancelled)
      raise(operation_cancelled{});
  }
};
template <class T, bool Shared> struct result_awaiter {
  std::shared_ptr<operation_state<T>> state;
  struct unsubscribe {
    result_awaiter* self;
    std::coroutine_handle<> handle;
    void operator()() const noexcept {
      std::optional<waiter> pending;
      {
        std::lock_guard lock{self->state->mutex};
        auto& entries = self->state->waiters;
        auto it = std::find_if(entries.begin(), entries.end(),
                               [this](const waiter& w) { return w.continuation.handle == handle; });
        if (it == entries.end())
          return;
        self->withdrawn = true;
        pending.emplace(std::move(*it));
        entries.erase(it);
      }
      pending->notify();
    }
  };
  bool withdrawn{};
  std::conditional_t<Shared, std::optional<std::stop_callback<unsubscribe>>, std::monostate>
      registration{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) {
    auto& p = h.promise();
    if (!state || state->runtime_token != p.runtime->root_scope().stop_.get_token())
      raise(std::logic_error{"invalid or foreign operation"});
    if (state->ready.load(std::memory_order_acquire))
      return false;
    auto permit = p.executor->reserve_continuation();
    if constexpr (Shared)
      registration.emplace(p.token, unsubscribe{this, h});
    std::lock_guard lock{state->mutex};
    if (state->ready.load(std::memory_order_relaxed))
      return false;
    if constexpr (Shared) {
      // 注册回调时可能已收到取消。持锁复查，使挂起与移除等待项互斥。
      if (p.token.stop_requested()) {
        withdrawn = true;
        return false;
      }
    }
    if (!permit)
      raise(std::runtime_error{"cannot reserve async continuation"});
    state->waiters.push_back({std::move(*permit), {h, &p}});
    return true;
  }
  auto await_resume() {
    if constexpr (Shared) {
      registration.reset();
      if (withdrawn)
        raise(operation_cancelled{});
    }
    state->check();
    if constexpr (!std::is_void_v<T>) {
      if constexpr (Shared)
        return std::shared_ptr<const T>(state, std::addressof(*state->value));
      else
        return T(std::move(*state->value));
    }
  }
};
} // namespace detail

/** @brief 单消费者结果句柄。丢弃句柄不会取消任务；完成后可用右值 get 或 co_await 取结果。 */
template <class T> class join_handle {
  friend class scope;
  explicit join_handle(std::shared_ptr<detail::operation_state<T>> state)
      : state_(std::move(state)) {}

public:
  join_handle(join_handle&&) noexcept = default;
  join_handle& operator=(join_handle&&) noexcept = default;
  /** @brief 帧已释放且结果可读取时返回 true。 */
  bool ready() const noexcept { return state_ && state_->ready.load(std::memory_order_acquire); }
  /** @brief 请求这一项操作取消。运行中的协程通过 token 协作退出。 */
  bool request_cancel() const noexcept { return state_ && !ready() && state_->stop.request_stop(); }
  /** @brief 操作已确认取消并完成清理时返回 true。 */
  bool cancelled() const noexcept { return ready() && state_->cancelled; }
  auto operator co_await() && noexcept {
    return detail::result_awaiter<T, false>{std::move(state_)};
  }
  /** @brief 消费已就绪的结果，将保存的失败传播给调用方。 */
  T get() && {
    if (!ready())
      detail::raise(std::logic_error{"operation is pending or consumed"});
    return std::move(*this).operator co_await().await_resume();
  }

private:
  std::shared_ptr<detail::operation_state<T>> state_;
};

template <class T>
result<join_handle<T>, execution::submit_error> scope::spawn(task<T>&& input,
                                                             execution::executor_ref target) {
  if (!input.frame_)
    return unexpected{execution::submit_error::invalid};
  using state_type = detail::operation_state<T>;
  auto h = input.frame_;
  auto& p = h.promise();
  detail::frame root{h, &p};
  execution::work_item start{[root]() noexcept {
    if (root.promise->token.stop_requested())
      root.promise->finish_root(root, true);
    else
      detail::resume(root);
  }};
  auto created = state_type::create(*this, true);
  if (!created)
    return unexpected{created.error()};
  auto state = std::move(*created);
  p.executor = target;
  p.runtime = &runtime_;
  p.token = state->stop.get_token();
  p.operation = state;
  p.finish_root = &state_type::finish;
  input.frame_ = {};
  auto posted = target.try_post(std::move(start));
  if (!posted) {
    p.operation.reset();
    input.frame_ = h;
    release();
    return unexpected{posted.error()};
  }
  return join_handle<T>{std::move(state)};
}
} // namespace caors::async

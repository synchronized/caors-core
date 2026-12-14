// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/task.h"
#include "caors/memory/default_resource.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace caors {
class timer_service;
}

namespace caors {

/** @brief 观察失败原因，业务错误仍保留在成功值中。 */
enum class operation_errc {
  invalid,           ///< 句柄已消费或属于其他运行时。
  pending,           ///< 尚未完成，可稍后再取。
  cancelled,         ///< 生产者确认取消或等待者撤回。
  no_permit,         ///< 执行器无法提供续体许可。
  exception,         ///< 操作失败或登记等待时出现异常。
  timed_out,         ///< 截止时间已过，受控子任务已结束。
  timer_rejected,    ///< 定时服务未配置或无法接纳定时任务。
  admission_rejected ///< 无法在作用域登记外部完成。
};

/** @brief 非抛出观察的错误详情。仅 exception 携带异常。 */
struct operation_failure {
  operation_errc code;
  std::exception_ptr exception{};
  std::optional<submit_error> submission{}; ///< 预留续体、定时任务或外部完成失败时的接纳原因。
};

/** @brief 操作终态与业务返回值分层保存，不自动展开嵌套 result。 */
template <class T> using async_outcome = result<T, operation_failure>;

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
template <class T, bool Shared, bool Withdraw = Shared, bool Observe = false> struct result_awaiter;
struct waiter {
  caors::continuation_permit permit;
  frame continuation;
  void notify() noexcept {
    if (!permit.try_post(work_item{[next = continuation]() noexcept { resume(next); }}))
      CAORS_FATAL("invalid async continuation permit");
  }
};
// 等待节点随协程帧存活，登记和发布均无需向运行时资源申请临时存储。
struct waiter_link {
  waiter pending{};
  waiter_link* next{};
};
struct group_progress {
  explicit group_progress(std::size_t count) : remaining(count) {}
  std::optional<waiter> arrive(std::size_t slot, bool cancel = false) noexcept {
    std::lock_guard lock{mutex};
    if (!remaining)
      return {};
    if (!cancel && --remaining)
      return {};
    remaining = 0;
    index = slot;
    cancelled = cancel;
    return std::exchange(pending, {});
  }
  std::mutex mutex;
  std::size_t remaining;
  std::size_t index{};
  bool cancelled{};
  std::optional<waiter> pending;
};
// 登记项驻留在等待协程帧中。持操作锁取走待投递许可，解锁后才唤醒等待方。
struct completion_link {
  completion_link* next{};
  group_progress* group{};
  std::size_t index{};
};
struct completion_state {
  explicit completion_state(std::stop_token identity) : runtime_token(std::move(identity)) {}
  std::stop_token runtime_token;
  std::mutex mutex;
  std::atomic<bool> ready{};
  completion_link* observers{};
};
struct join_access;
struct scope_join {
  scope& target;
  waiter pending{};
  scope_join* next{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h);
  void await_resume() const noexcept {}
};
struct propagate_stop {
  std::stop_source child;
  void operator()() noexcept { child.request_stop(); }
};
}
template <class T> class join_handle;
template <class T> class completion_source;
template <class T> class shared_operation;
template <class T> using completion_pair = std::pair<completion_source<T>, shared_operation<T>>;
template <class T = void>
result<completion_pair<T>, caors::submit_error> make_completion(async_runtime&);
template <class T = void> result<completion_pair<T>, caors::submit_error> make_completion(scope&);

/** @brief 运行时配置。资源须活过所有操作和结果句柄；回调处理无人观察的失败。 */
struct runtime_options {
  caors::memory_resource& resource = caors::default_resource();
  std::size_t max_active_operations = (std::numeric_limits<std::size_t>::max)();
  void (*on_unhandled_error)(std::exception_ptr) noexcept = [](std::exception_ptr) noexcept {
    std::terminate();
  };
  caors::timer_service* timers{}; ///< 可选的借用服务，须活过定时操作及其清理。
};

/** @brief 任务和外部生产者的结构化所有者。父作用域与运行时须活过子作用域。 */
class scope final {
public:
  scope(const scope&) = delete;
  scope& operator=(const scope&) = delete;
  ~scope() {
    if (!empty())
      CAORS_FATAL("async scope destroyed with active operations");
  }
  /** @brief 创建使用同一运行时的子作用域，继承父级的关闭约束和取消请求。 */
  [[nodiscard]] scope make_child() { return scope{runtime_, options_, this}; }
  /** @brief 等到本组及后代活动数归零，在原执行器恢复。关闭后再等待可确保排空。 */
  [[nodiscard]] detail::scope_join join() noexcept { return {*this}; }
  /** @brief 启动一个根任务，接纳失败时保留传入的任务。 */
  template <class T>
  result<join_handle<T>, caors::submit_error> spawn(task<T>&& input, caors::executor_ref target);
  /** @brief 关闭新接纳，已接纳任务仍可完成。 */
  void close() noexcept {
    std::lock_guard lock{mutex_};
    closed_ = true;
  }
  /** @brief 请求取消所有属于此 scope 的任务。尚未开始执行的任务将跳过协程体。 */
  void request_cancel() noexcept { stop_.request_stop(); }
  /** @brief 取得本作用域的协作取消令牌，关闭接纳不会请求取消。 */
  [[nodiscard]] std::stop_token get_stop_token() const noexcept { return stop_.get_token(); }
  /** @brief 返回尚未完成清理的根任务和外部生产者数。 */
  std::size_t active_operations() const noexcept {
    std::lock_guard lock{mutex_};
    return active_;
  }
  /** @brief 查询所有操作是否已经清理。 */
  bool empty() const noexcept { return active_operations() == 0; }

private:
  friend class async_runtime;
  friend struct detail::scope_join;
  friend struct detail::group_wait;
  template <class> friend struct detail::operation_state;
  template <class, bool, bool, bool> friend struct detail::result_awaiter;
  scope(async_runtime& runtime, runtime_options options, scope* parent = nullptr)
      : runtime_(runtime), options_(options), parent_(parent) {
    if (parent_)
      parent_stop_.emplace(parent_->stop_.get_token(), detail::propagate_stop{stop_});
  }
  bool try_acquire_local(caors::submit_error& failure) noexcept {
    std::lock_guard lock{mutex_};
    if (closed_ || active_ == options_.max_active_operations) {
      failure = closed_ ? caors::submit_error::closed : caors::submit_error::full;
      return false;
    }
    ++active_;
    return true;
  }
  bool try_acquire(caors::submit_error& failure) noexcept {
    if (parent_ && !parent_->try_acquire(failure))
      return false;
    if (try_acquire_local(failure))
      return true;
    if (parent_)
      parent_->release();
    return false;
  }
  void release() noexcept {
    auto* parent = parent_;
    detail::scope_join* waiting{};
    {
      std::lock_guard lock{mutex_};
      if (--active_ == 0)
        waiting = std::exchange(joins_, nullptr);
    }
    // 投递后等待者就能释放自己的帧或已排空的作用域，须先取走下一项和许可。
    while (waiting) {
      auto pending = std::move(waiting->pending);
      waiting = waiting->next;
      pending.notify();
    }
    if (parent)
      parent->release();
  }
  async_runtime& runtime_;
  runtime_options options_;
  scope* parent_;
  mutable std::mutex mutex_;
  std::stop_source stop_;
  std::optional<std::stop_callback<detail::propagate_stop>> parent_stop_;
  detail::scope_join* joins_{};
  std::size_t active_{};
  bool closed_{};
};

/** @brief 显式异步运行时，借用执行器。析构前须停止并发访问并排空自己的操作。 */
class async_runtime final {
public:
  explicit async_runtime(runtime_options options = {}) : root_(*this, options) {}
  /** @brief 取得本运行时的根作用域。 */
  scope& root_scope() noexcept { return root_; }
  /** @brief 返回宿主为此运行时提供的定时服务，未配置时为空。 */
  caors::timer_service* timers() const noexcept { return root_.options_.timers; }
  void close() noexcept { root_.close(); }
  void request_cancel() noexcept { root_.request_cancel(); }
  bool drained() const noexcept { return root_.empty(); }
  std::size_t active_operations() const noexcept { return root_.active_operations(); }

private:
  scope root_;
};

namespace detail {
template <class P> bool scope_join::await_suspend(std::coroutine_handle<P> h) {
  auto& p = detail::frame_promise(h);
  if (&target.runtime_ != p.runtime)
    raise(std::logic_error{"cannot join a foreign scope"});
  for (auto* owner = p.owner; owner; owner = owner->parent_)
    if (owner == &target)
      raise(std::logic_error{"cannot join own scope or ancestor"});
  if (target.empty())
    return false;
  auto permit = p.executor->reserve_continuation();
  std::lock_guard lock{target.mutex_};
  if (target.active_ == 0)
    return false;
  if (!permit)
    raise(std::runtime_error{"cannot reserve scope join continuation"});
  pending = {std::move(*permit), {h, &p}};
  next = std::exchange(target.joins_, this);
  return true;
}

template <class T> struct operation_state : completion_state {
  using value_type = std::conditional_t<std::is_void_v<T>, std::monostate, T>;
  static result<std::shared_ptr<operation_state>, caors::submit_error> create(scope& owner,
                                                                              bool cancellable) {
    caors::submit_error failure{};
    if (!owner.try_acquire(failure)) {
      return unexpected{failure};
    }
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
      : completion_state(owner.runtime_.root_scope().stop_.get_token()), home(owner),
        on_error(owner.options_.on_unhandled_error) {}
  ~operation_state() {
    if (error && !observed && on_error)
      on_error(error);
  }
  scope& home;
  void (*on_error)(std::exception_ptr) noexcept;
  waiter_link* first{};
  waiter_link* last{};
  std::optional<value_type> value;
  std::exception_ptr error;
  std::atomic<bool> observed{};
  std::stop_source stop{std::nostopstate};
  std::optional<std::stop_callback<propagate_stop>> parent_stop;
  bool cancelled{};
  void publish() noexcept {
    waiter_link* notify;
    {
      std::unique_lock lock{mutex};
      notify = std::exchange(first, nullptr);
      last = nullptr;
      ready.store(true, std::memory_order_release);
      while (observers) {
        auto* entry = std::exchange(observers, observers->next);
        if (auto wake = entry->group->arrive(entry->index)) {
          lock.unlock();
          wake->notify();
          lock.lock();
        }
      }
    }
    // 投递后接收线程可立即销毁当前帧，先移出许可并读取下一项。
    while (notify) {
      auto pending = std::move(notify->pending);
      notify = notify->next;
      pending.notify();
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
template <class T, bool Shared>
using observed_value =
    std::conditional_t<Shared && !std::is_void_v<T>, std::shared_ptr<const T>, T>;

template <class T, bool Shared>
async_outcome<observed_value<T, Shared>>
read_outcome(const std::shared_ptr<operation_state<T>>& state) noexcept {
  if (!state)
    return unexpected{operation_failure{operation_errc::invalid}};
  if (!state->ready.load(std::memory_order_acquire))
    return unexpected{operation_failure{operation_errc::pending}};
  state->observed = true;
  if (state->error)
    return unexpected{operation_failure{operation_errc::exception, state->error}};
  if (state->cancelled)
    return unexpected{operation_failure{operation_errc::cancelled}};
  if constexpr (std::is_void_v<T>)
    return {};
  else if constexpr (Shared)
    return std::shared_ptr<const T>(state, std::addressof(*state->value));
  else {
    static_assert(std::is_nothrow_move_constructible_v<T>);
    return std::move(*state->value);
  }
}

template <class T>
async_outcome<T> take_outcome(std::shared_ptr<operation_state<T>>& state) noexcept {
  if (state && !state->ready.load(std::memory_order_acquire))
    return unexpected{operation_failure{operation_errc::pending}};
  return read_outcome<T, false>(std::exchange(state, {}));
}

template <class T, bool Shared, bool Withdraw, bool Observe> struct result_awaiter {
  std::shared_ptr<operation_state<T>> state;
  waiter_link link{};
  struct unsubscribe {
    result_awaiter* self;
    void operator()() const noexcept {
      waiter pending{};
      {
        auto& op = *self->state;
        std::lock_guard lock{op.mutex};
        // 注册时可能已收到取消，也可能由发布者先摘走整条链。
        waiter_link* previous{};
        auto** entry = &op.first;
        while (*entry && *entry != &self->link) {
          previous = *entry;
          entry = &previous->next;
        }
        if (!*entry)
          return;
        *entry = self->link.next;
        if (op.last == &self->link)
          op.last = previous;
        self->withdrawn = true;
        pending = std::move(self->link.pending);
      }
      pending.notify();
    }
  };
  bool withdrawn{};
  std::conditional_t<Withdraw, std::optional<std::stop_callback<unsubscribe>>, std::monostate>
      registration{};
  std::conditional_t<Observe, std::optional<operation_failure>, std::monostate> failure{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept(Observe) {
#if CAORS_HAS_EXCEPTIONS
    if constexpr (Observe) {
      try {
        return suspend(h);
      } catch (...) {
        failure = operation_failure{operation_errc::exception, std::current_exception()};
        return false;
      }
    } else
#endif
    {
      return suspend(h);
    }
  }
  template <class P> bool suspend(std::coroutine_handle<P> h) {
    auto& p = detail::frame_promise(h);
    if (!state || state->runtime_token != p.runtime->root_scope().stop_.get_token()) {
      if constexpr (Observe) {
        failure = operation_failure{operation_errc::invalid};
        return false;
      } else {
        raise(std::logic_error{"invalid or foreign operation"});
      }
    }
    if (state->ready.load(std::memory_order_acquire))
      return false;
    auto permit = p.executor->reserve_continuation();
    if constexpr (Withdraw)
      registration.emplace(p.token, unsubscribe{this});
    std::lock_guard lock{state->mutex};
    if (state->ready.load(std::memory_order_relaxed))
      return false;
    if constexpr (Withdraw) {
      // 注册回调时可能已收到取消。持锁复查，使挂起与移除等待项互斥。
      if (p.token.stop_requested()) {
        withdrawn = true;
        return false;
      }
    }
    if (!permit) {
      if constexpr (Observe) {
        failure = operation_failure{operation_errc::no_permit, {}, permit.error()};
        return false;
      } else {
        raise(std::runtime_error{"cannot reserve async continuation"});
      }
    }
    link.pending = {std::move(*permit), {h, &p}};
    if (state->last)
      state->last->next = &link;
    else
      state->first = &link;
    state->last = &link;
    return true;
  }
  auto await_resume() noexcept(Observe) {
    if constexpr (Withdraw)
      registration.reset();
    if constexpr (Observe) {
      using output = async_outcome<observed_value<T, Shared>>;
      if (failure)
        return output{unexpected{*failure}};
      if (withdrawn)
        return output{unexpected{operation_failure{operation_errc::cancelled}}};
      return read_outcome<T, Shared>(std::exchange(state, {}));
    } else {
      if (withdrawn)
        raise(operation_cancelled{});
      state->check();
      if constexpr (!std::is_void_v<T>) {
        if constexpr (Shared)
          return std::shared_ptr<const T>(state, std::addressof(*state->value));
        else
          return T(std::move(*state->value));
      }
    }
  }
};

template <class T, bool Shared, bool Withdraw> class observation {
public:
  explicit observation(std::shared_ptr<operation_state<T>> state) noexcept
      : state_(std::move(state)) {}
  observation(observation&&) noexcept = default;
  auto operator co_await() && noexcept {
    return result_awaiter<T, Shared, Withdraw, true>{std::move(state_)};
  }

private:
  std::shared_ptr<operation_state<T>> state_;
};
} // namespace detail

/** @brief 单消费者结果句柄。丢弃句柄不会取消任务；完成后可用右值 get 或 co_await 取结果。 */
template <class T> class join_handle {
  friend class scope;
  friend struct detail::join_access;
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
  /** @brief 非抛出读取。pending 保留句柄，其余终态消费一次，值须可无异常移动。 */
  [[nodiscard]] async_outcome<T> try_get() && noexcept { return detail::take_outcome(state_); }
  /** @brief 移交观察权，等待任务实际结束。值须可无异常移动。 */
  [[nodiscard]] auto observe() && noexcept {
    return detail::observation<T, false, false>{std::move(state_)};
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
result<join_handle<T>, caors::submit_error> scope::spawn(task<T>&& input,
                                                         caors::executor_ref target) {
  if (!input.frame_)
    return unexpected{caors::submit_error::invalid};
  using state_type = detail::operation_state<T>;
  auto h = input.frame_;
  auto& p = detail::frame_promise(h);
  detail::frame root{h, &p};
  caors::work_item start{[root]() noexcept {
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
  p.owner = this;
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
} // namespace caors

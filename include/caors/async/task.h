// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/config.h"
#include "caors/execution/executor_ref.h"
#include "caors/memory/default_resource.h"

#include <algorithm>
#include <concepts>
#include <coroutine>
#include <exception>
#include <memory>
#include <optional>
#include <stop_token>
#include <tuple>
#include <type_traits>
#include <utility>

namespace caors {
class scope;
class async_runtime;
template <class T> class task;
template <class T> class join_handle;
template <class T> class shared_operation;
struct schedule_on;
struct yield;
namespace this_coro {
struct cancellation_token;
struct runtime;
struct executor;
}

/** @brief 协程形参标记。资源可隐式传入，须活过该帧并支持实际分配与释放线程。 */
struct frame_resource {
  caors::memory_resource& resource; ///< 仅用于这次调用产生的协程帧。
  constexpr frame_resource(caors::memory_resource& value) noexcept : resource(value) {}
};

namespace detail {
CAORS_API void* allocate_frame(std::size_t bytes, std::size_t alignment,
                               caors::memory_resource& resource);
CAORS_API void deallocate_frame(void* ptr, std::size_t alignment) noexcept;
struct promise_base;
struct scope_join;
struct timer_environment;
struct timer_wait;
struct group_wait;
template <class T, bool Shared, bool Withdraw> class observation;
struct budget_wait;
struct frame {
  std::coroutine_handle<> handle{};
  promise_base* promise{};
};
// Clang 配合 MSVC 14.41 标准库时，标准库传给内建函数的对齐为 0。
// 对扩展对齐的 promise，双向转换都须按真实对齐定位，保持帧布局及分配次数不变。
template <class P> std::coroutine_handle<P> handle_from_promise(P& promise) noexcept {
#if defined(__clang__) && defined(_MSVC_STL_VERSION)
  return std::coroutine_handle<P>::from_address(
      __builtin_coro_promise(std::addressof(promise), alignof(P), true));
#else
  return std::coroutine_handle<P>::from_promise(promise);
#endif
}
template <class P> P& frame_promise(std::coroutine_handle<P> handle) noexcept {
#if defined(__clang__) && defined(_MSVC_STL_VERSION)
  return *static_cast<P*>(__builtin_coro_promise(handle.address(), alignof(P), false));
#else
  return handle.promise();
#endif
}
struct resume_batch {
  frame next{};
  frame finished{};
  unsigned remaining{};
  std::coroutine_handle<> transfer(frame target) noexcept;
};
// 阻断普通名字查找，只允许通过关联命名空间显式适配。
void caors_as_task();
template <class> inline constexpr bool task_value = false;
template <class T> inline constexpr bool task_value<task<T>> = true;
template <class> inline constexpr bool shared_wait = false;
template <class T> inline constexpr bool shared_wait<shared_operation<T>> = true;

template <class R>
concept external_request =
    std::same_as<R, std::remove_cvref_t<R>> && !shared_wait<R> &&
    requires(scope& owner, R&& request) {
      requires task_value<decltype(caors_as_task(owner, std::move(request)))>;
    };

struct promise_base {
  // 只有这些等待点会通过执行器重建 resume_batch；外部回调用完成通知接入。
  template <class T> task<T>&& await_transform(task<T>&& child) const noexcept {
    return std::move(child);
  }
  template <class T> join_handle<T>&& await_transform(join_handle<T>&& result) const noexcept {
    return std::move(result);
  }
  template <class T>
  const shared_operation<T>& await_transform(const shared_operation<T>& op) const noexcept {
    return op;
  }
  schedule_on&& await_transform(schedule_on&& op) const noexcept { return std::move(op); }
  yield&& await_transform(yield&& op) const noexcept { return std::move(op); }
  this_coro::runtime&& await_transform(this_coro::runtime&& op) const noexcept {
    return std::move(op);
  }
  this_coro::executor&& await_transform(this_coro::executor&& op) const noexcept {
    return std::move(op);
  }
  scope_join&& await_transform(scope_join&& op) const noexcept { return std::move(op); }
  timer_environment&& await_transform(timer_environment&& op) const noexcept {
    return std::move(op);
  }
  timer_wait&& await_transform(timer_wait&& op) const noexcept { return std::move(op); }
  budget_wait&& await_transform(budget_wait&& op) const noexcept { return std::move(op); }
  template <class T, bool S, bool W>
  observation<T, S, W>&& await_transform(observation<T, S, W>&& op) const noexcept {
    return std::move(op);
  }
  group_wait&& await_transform(group_wait&& op) const noexcept { return std::move(op); }
  this_coro::cancellation_token&&
  await_transform(this_coro::cancellation_token&& op) const noexcept {
    return std::move(op);
  }
  // 当前任务持有作用域的活动登记。适配所得子任务沿用内建等待路径。
  template <external_request R> auto await_transform(R&& request) const {
    return caors_as_task(*owner, std::move(request));
  }
  std::optional<executor_ref> executor;
  async_runtime* runtime{};
  scope* owner{};
  std::stop_token token;
  frame parent{};
  continuation_permit return_permit;
  bool switched{};
  resume_batch* batch{};
  std::exception_ptr error;
  std::shared_ptr<void> operation;
  void (*finish_root)(frame, bool) noexcept {};
  std::suspend_always initial_suspend() const noexcept { return {}; }
  void unhandled_exception() noexcept { error = std::current_exception(); }
  struct final_awaiter : std::suspend_always {
    template <class P>
    std::coroutine_handle<> await_suspend(std::coroutine_handle<P> h) const noexcept;
  };
  final_awaiter final_suspend() const noexcept { return {}; }
};
inline std::coroutine_handle<> resume_batch::transfer(frame target) noexcept {
  target.promise->batch = this;
  if (remaining) {
    --remaining;
    return target.handle;
  }
  next = target;
  return std::noop_coroutine();
}
inline void resume(frame current) noexcept {
  // 分段对称转移限制 Web Debug 调用栈。
  resume_batch batch{current};
  while (batch.next.handle) {
    current = std::exchange(batch.next, {});
    current.promise->batch = &batch;
    batch.remaining = 32;
    current.handle.resume();
  }
  if (!batch.finished.handle)
    return;
  auto& p = *batch.finished.promise;
  const auto caller = p.parent;
  if (!caller.handle) {
    p.finish_root(batch.finished, false);
    return;
  }
  // 父帧一旦恢复即可销毁子帧。等子帧的 resume 返回后再投递，避免与最终挂起竞争。
  auto permit = std::move(p.return_permit);
  if (!permit.try_post(work_item{[caller]() noexcept { resume(caller); }}))
    CAORS_FATAL("invalid return permit");
}
template <class P>
std::coroutine_handle<>
promise_base::final_awaiter::await_suspend(std::coroutine_handle<P> h) const noexcept {
  auto& p = detail::frame_promise(h);
  if (p.parent.handle && !p.switched)
    return p.batch->transfer(p.parent);
  p.batch->finished = {h, &p};
  return std::noop_coroutine();
}
template <class T> struct task_result {
  static_assert(std::is_move_constructible_v<T> && !std::is_reference_v<T>);
  std::optional<T> value;
  template <class U> void return_value(U&& v) { value.emplace(std::forward<U>(v)); }
};
template <> struct task_result<void> {
  void return_void() const noexcept {}
};
} // namespace detail

/** @brief 惰性、只移动的单消费者协程。未启动时拥有根帧，等待时将子帧交给父帧。
 * 第三方可在请求的命名空间中定义 task<R> caors_as_task(scope&, Request)。
 * 仅接受非 const 右值。适配协程按值持有请求，借用当前作用域，按值返回子任务。
 */
template <class T = void> class task {
public:
  struct promise_type : detail::promise_base, detail::task_result<T> {
    promise_type() noexcept = default;
    static void* operator new(std::size_t size) {
      return detail::allocate_frame(size, frame_alignment(), caors::default_resource());
    }
    // 只识别明确声明的帧资源形参，成员函数的隐式对象和普通 PMR 参数均可共存。
    template <class... Args>
      requires(std::same_as<Args, frame_resource> || ...)
    static void* operator new(std::size_t size, const Args&... args) {
      auto& selected = std::get<const frame_resource&>(std::tie(args...));
      return detail::allocate_frame(size, frame_alignment(), selected.resource);
    }
    static void operator delete(void* ptr) noexcept {
      detail::deallocate_frame(ptr, frame_alignment());
    }
    task get_return_object() noexcept { return task{detail::handle_from_promise(*this)}; }

  private:
    static constexpr std::size_t frame_alignment() noexcept {
      return (std::max)(config::default_new_alignment, alignof(promise_type));
    }
  };
  task(task&& other) noexcept : frame_(std::exchange(other.frame_, {})) {}
  ~task() {
    if (frame_)
      frame_.destroy();
  }
  struct awaiter;
  /** @brief 消费任务并继承父环境，子任务异常在恢复父任务时重抛。 */
  [[nodiscard]] awaiter operator co_await() && noexcept { return {{}, std::move(*this)}; }

private:
  friend class scope;
  using handle = std::coroutine_handle<promise_type>;
  explicit task(handle h) noexcept : frame_(h) {}
  handle frame_;
};
template <class T> struct task<T>::awaiter : std::suspend_always {
  task child;
  template <class P>
  std::coroutine_handle<> await_suspend(std::coroutine_handle<P> parent) const noexcept {
    if (!child.frame_)
      CAORS_FATAL("await of consumed task");
    auto& p = detail::frame_promise(child.frame_);
    auto& caller = detail::frame_promise(parent);
    p.parent = {parent, &caller};
    p.executor = caller.executor;
    p.runtime = caller.runtime;
    p.owner = caller.owner;
    p.token = caller.token;
    return caller.batch->transfer({child.frame_, &p});
  }
  T await_resume() {
    auto& p = detail::frame_promise(child.frame_);
    if (p.error)
      std::rethrow_exception(p.error);
    if constexpr (!std::is_void_v<T>)
      return std::move(*p.value);
  }
};

/** @brief 显式切换到目标执行器。无法预留时返回提交错误并在原执行器继续。 */
struct schedule_on {
  caors::executor_ref target;
  result<void, caors::submit_error> status{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> self) noexcept {
    auto& p = detail::frame_promise(self);
    auto dest = target.reserve_continuation();
    if (!dest) {
      status = unexpected{dest.error()};
      return false;
    }
    if (p.parent.handle && !p.switched) {
      auto home = p.executor->reserve_continuation();
      if (!home) {
        status = unexpected{home.error()};
        return false;
      }
      p.return_permit = std::move(*home);
      p.switched = true;
    }
    p.executor = target;
    detail::frame next{self, &p};
    if (!dest->try_post(caors::work_item{[next]() noexcept { detail::resume(next); }}))
      CAORS_FATAL("invalid schedule permit");
    return true;
  }
  auto await_resume() const noexcept { return status; }
};
/** @brief 将当前协程重新排入当前执行器，预留失败时返回提交错误。 */
struct yield {
  result<void, caors::submit_error> status{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
    auto& p = detail::frame_promise(h);
    auto permit = p.executor->reserve_continuation();
    if (!permit) {
      status = unexpected{permit.error()};
      return false;
    }
    detail::frame next{h, &p};
    if (!permit->try_post(caors::work_item{[next]() noexcept { detail::resume(next); }}))
      CAORS_FATAL("invalid yield permit");
    return true;
  }
  auto await_resume() const noexcept { return status; }
};
namespace this_coro {
/** @brief 取得启动当前任务的运行时。 */
struct runtime : std::suspend_never {
  async_runtime* owner{};
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
    owner = detail::frame_promise(h).runtime;
    return false;
  }
  async_runtime& await_resume() const noexcept { return *owner; }
};
/** @brief 取得当前协程执行器的借用句柄。 */
struct executor : std::suspend_never {
  std::optional<caors::executor_ref> target;
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
    target = detail::frame_promise(h).executor;
    return false;
  }
  caors::executor_ref await_resume() const noexcept { return *target; }
};
/** @brief 查询当前协程继承的 scope 取消令牌。 */
struct cancellation_token : std::suspend_never {
  std::stop_token token;
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) noexcept {
    token = detail::frame_promise(h).token;
    return false;
  }
  std::stop_token await_resume() const noexcept { return token; }
};
}
} // namespace caors

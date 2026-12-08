// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"
#include <array>
#include <span>

namespace caors::async::detail {
struct join_access {
  template <class T> static std::shared_ptr<completion_state> state(join_handle<T>& handle) {
    return handle.state_;
  }
};

struct group_entry {
  std::shared_ptr<completion_state> state;
  completion_link link{};
};

struct group_subscription {
  std::span<group_entry> entries;
  group_progress progress;
  std::size_t registered{};
  struct cancel {
    group_progress& progress;
    void operator()() const noexcept {
      if (auto pending = progress.arrive(0, true))
        pending->notify();
    }
  };
  std::optional<std::stop_callback<cancel>> stop;
  ~group_subscription() {
    stop.reset();
    for (auto& entry : entries.first(registered)) {
      auto& op = *entry.state;
      std::lock_guard lock{op.mutex};
      auto** link = &op.observers;
      while (*link && *link != &entry.link)
        link = &(*link)->next;
      if (*link)
        *link = (*link)->next;
    }
  }
};

struct group_wait {
  group_subscription& group;
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) {
    auto& p = detail::frame_promise(h);
    const auto identity = p.runtime->root_scope().stop_.get_token();
    for (const auto& entry : group.entries)
      if (!entry.state || entry.state->runtime_token != identity)
        raise(std::logic_error{"invalid or foreign join handle"});
    for (auto& entry : group.entries) {
      const auto index = group.registered++;
      auto& op = *entry.state;
      std::lock_guard lock{op.mutex};
      if (op.ready.load(std::memory_order_relaxed)) {
        group.progress.arrive(index);
      } else {
        entry.link = {op.observers, &group.progress, index};
        op.observers = &entry.link;
      }
    }
    group.stop.emplace(p.token, group_subscription::cancel{group.progress});
    {
      std::lock_guard lock{group.progress.mutex};
      if (!group.progress.remaining)
        return false;
    }
    auto permit = p.executor->reserve_continuation();
    std::lock_guard lock{group.progress.mutex};
    if (!group.progress.remaining)
      return false;
    if (!permit)
      raise(std::runtime_error{"cannot reserve group continuation"});
    group.progress.pending.emplace(waiter{std::move(*permit), {h, &p}});
    return true;
  }
  std::size_t await_resume() const {
    if (group.progress.cancelled)
      raise(operation_cancelled{});
    return group.progress.index;
  }
};

template <bool Any, std::size_t N>
task<std::conditional_t<Any, std::size_t, void>> wait_group(std::array<group_entry, N> entries) {
  group_subscription group{entries, group_progress{Any ? 1 : N}, 0, {}};
  auto index = co_await group_wait{group};
  if constexpr (Any)
    co_return index;
}
} // namespace caors::async::detail

namespace caors::async {
/** @brief 等待全部已启动任务进入终态。结果和异常留给各自的句柄读取。 */
template <class... T> task<void> when_all(join_handle<T>&... handles) {
  return detail::wait_group<false>(std::array<detail::group_entry, sizeof...(T)>{
      detail::group_entry{detail::join_access::state(handles)}...});
}
/** @brief 返回首个就绪任务的零基下标。所有输入句柄及其操作继续由调用方管理。 */
template <class... T>
  requires(sizeof...(T) > 0)
task<std::size_t> when_any(join_handle<T>&... handles) {
  return detail::wait_group<true>(std::array<detail::group_entry, sizeof...(T)>{
      detail::group_entry{detail::join_access::state(handles)}...});
}
} // namespace caors::async

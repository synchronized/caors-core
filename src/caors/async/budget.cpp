// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/budget.h"
#include "../memory/budget_request.h"
#include "caors/memory/allocator.h"

namespace caors {
namespace detail {
struct budget_node : budget_request {
  waiter pending{};
  struct cancel_request {
    budget_request& request;
    void operator()() const noexcept { request.cancel(); }
  };
  std::optional<std::stop_callback<cancel_request>> stop{};

  static void deliver(budget_request& request) noexcept {
    // 投递后其他线程可立即销毁协程帧。
    auto next = std::move(static_cast<budget_node&>(request).pending);
    next.notify();
  }
};

struct budget_wait {
  budget_node& node;
  std::size_t capacity;
  bool await_ready() const noexcept { return false; }
  template <class P> bool await_suspend(std::coroutine_handle<P> h) const noexcept {
    auto& p = frame_promise(h);
    auto permit = p.executor->reserve_continuation();
    if (permit)
      node.pending = {std::move(*permit), {h, &p}};
    node.stop.emplace(p.token, budget_node::cancel_request{node});
    return node.submit(capacity, static_cast<bool>(permit));
  }
  budget_result await_resume() const noexcept {
    node.stop.reset();
    using status = budget_request::status;
    switch (node.outcome) {
    case status::granted:
      return std::move(node.value);
    case status::closed:
      return unexpected{budget_wait_error::closed};
    case status::cancelled:
      return unexpected{budget_wait_error::cancelled};
    case status::oversized:
      return unexpected{budget_wait_error::oversized};
    case status::full:
      return unexpected{budget_wait_error::full};
    case status::no_permit:
      return unexpected{budget_wait_error::no_permit};
    default:
      CAORS_FATAL("budget request resumed before completion");
    }
  }
};
} // namespace detail

namespace {
task<budget_result> acquire_budget(std::shared_ptr<memory_budget> budget, std::size_t capacity,
                                   std::size_t bytes, budget_limit_policy policy) {
  detail::budget_node node{{*budget, bytes, detail::budget_node::deliver,
                            policy == budget_limit_policy::wait_for_growth}};
  co_return co_await detail::budget_wait{node, capacity};
}
} // namespace

budget_queue::budget_queue(std::size_t limit, std::size_t waiter_capacity)
    : budget_(std::allocate_shared<memory_budget>(allocator<memory_budget>{}, limit)),
      capacity_(waiter_capacity) {}

budget_queue::~budget_queue() { close(); }

task<budget_result> budget_queue::acquire(std::size_t bytes) const {
  return acquire(bytes, budget_limit_policy::reject);
}

task<budget_result> budget_queue::acquire(std::size_t bytes, budget_limit_policy policy) const {
  return acquire_budget(budget_, capacity_, bytes, policy);
}

void budget_queue::close() noexcept { detail::budget_request::close(*budget_); }
} // namespace caors

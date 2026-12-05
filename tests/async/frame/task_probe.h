// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/executor_ref.h"

#include <atomic>
#include <coroutine>
#include <exception>
#include <optional>

// P09 只探测帧所有权与恢复路径，公共 Async API 由后续 runtime/scope 承接。
namespace frame_probe {
using namespace caors::execution;

class task {
public:
  struct promise_type;
  using handle = std::coroutine_handle<promise_type>;
  struct awaiter;

  explicit task(handle frame = {}) noexcept : frame_(frame) {}
  task(task&& other) noexcept : frame_(std::exchange(other.frame_, {})) {}
  ~task() {
    if (frame_)
      frame_.destroy();
  }
  awaiter operator co_await() && noexcept;

private:
  friend class operation;
  handle frame_;
};

struct resume_batch {
  task::handle next;
  unsigned remaining{};
  std::coroutine_handle<> transfer(task::handle frame) noexcept;
};

inline void resume_chain(task::handle frame) noexcept;

struct task::promise_type {
  promise_type() noexcept = default;
  std::optional<executor_ref> executor;
  handle parent;
  resume_batch* batch{};
  continuation_permit return_permit;
  std::atomic<bool>* completed{};

  task get_return_object() noexcept { return task{handle::from_promise(*this)}; }
  std::suspend_always initial_suspend() noexcept { return {}; }
  void return_void() noexcept {}
  void unhandled_exception() noexcept { std::terminate(); }

  struct finish : std::suspend_always {
    std::coroutine_handle<> await_suspend(handle self) const noexcept {
      auto& promise = self.promise();
      const auto caller = promise.parent;
      if (!caller) {
        promise.completed->store(true, std::memory_order_release);
        return std::noop_coroutine();
      }
      if (!promise.left_parent)
        return promise.batch->transfer(caller);
      // 投递成功后父任务可以立即释放此帧，只操作栈上的许可与句柄副本。
      auto permit = std::move(promise.return_permit);
      if (!permit.try_post(work_item{[caller]() noexcept { resume_chain(caller); }}))
        std::terminate();
      return std::noop_coroutine();
    }
  };
  bool left_parent{};
  finish final_suspend() noexcept { return {}; }
};

inline std::coroutine_handle<> resume_batch::transfer(task::handle frame) noexcept {
  frame.promise().batch = this;
  if (remaining) {
    --remaining;
    return frame;
  }
  next = frame;
  return std::noop_coroutine();
}

inline void resume_chain(task::handle frame) noexcept {
  // Web Debug 的对称转移可能占用原生栈。每段结束先退回本次投递的循环，不占新队列席位。
  resume_batch batch{frame};
  while (batch.next) {
    frame = std::exchange(batch.next, {});
    frame.promise().batch = &batch;
    batch.remaining = 32;
    frame.resume();
  }
}

struct task::awaiter : std::suspend_always {
  task child;
  std::coroutine_handle<> await_suspend(handle parent) const noexcept {
    auto frame = child.frame_;
    frame.promise().parent = parent;
    frame.promise().executor = parent.promise().executor;
    return parent.promise().batch->transfer(frame);
  }
};

inline task::awaiter task::operator co_await() && noexcept { return {{}, std::move(*this)}; }

struct switch_to {
  executor_ref target;
  caors::result<void, submit_error> result{};
  bool await_ready() const noexcept { return false; }
  bool await_suspend(task::handle self) noexcept {
    auto& promise = self.promise();
    auto destination = target.reserve_continuation();
    if (!destination) {
      result = caors::unexpected{destination.error()};
      return false;
    }
    if (promise.parent && !promise.left_parent) {
      auto home = promise.executor->reserve_continuation();
      if (!home) {
        result = caors::unexpected{home.error()};
        return false;
      }
      promise.return_permit = std::move(*home);
      promise.left_parent = true;
    }
    promise.executor = target;
    if (!destination->try_post(work_item{[self]() noexcept { resume_chain(self); }}))
      std::terminate();
    return true;
  }
  auto await_resume() const noexcept { return result; }
};

// 显式拥有一个根帧；生产版由 runtime 追踪 operation 的寿命。
class operation {
public:
  explicit operation(task&& root) noexcept : root_(std::move(root)) {}
  ~operation() {
    if (started_ && !completed())
      std::terminate();
  }
  caors::result<void, submit_error> start(executor_ref executor) noexcept {
    if (started_ || !root_.frame_)
      return caors::unexpected{submit_error::invalid};
    auto frame = root_.frame_;
    frame.promise().executor = executor;
    frame.promise().completed = &completed_;
    started_ = true;
    auto result = executor.try_post(work_item{[frame]() noexcept { resume_chain(frame); }});
    if (!result)
      started_ = false;
    return result;
  }
  bool completed() const noexcept { return completed_.load(std::memory_order_acquire); }

private:
  task root_;
  std::atomic<bool> completed_{};
  bool started_{};
};

struct lifetime {
  int* destructions;
  explicit lifetime(int& count) noexcept : destructions(&count) {}
  lifetime(lifetime&& other) noexcept : destructions(std::exchange(other.destructions, nullptr)) {}
  ~lifetime() {
    if (destructions)
      ++*destructions;
  }
};

task peer_child(executor_ref target, lifetime parameter, int& phase);
} // namespace frame_probe

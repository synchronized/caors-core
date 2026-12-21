// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <coroutine>
#include <cstdio>

namespace {
struct task {
  struct promise_type {
    int value = 0;
    task get_return_object() noexcept {
      return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int result) noexcept { value = result; }
    void unhandled_exception() noexcept {}
  };
  std::coroutine_handle<promise_type> handle;
};

struct status {
  explicit operator bool() const noexcept { return true; }
};

struct schedule_on {
  bool& posted;
  bool await_ready() const noexcept { return false; }
  bool await_suspend(std::coroutine_handle<>) const noexcept {
    posted = true;
    return true;
  }
  status await_resume() const noexcept { return {}; }
};

task child(bool& posted) {
  // 保留 Async 跨执行器子任务的条件表达式，直接观察首次恢复是否完成投递。
  if (!(co_await schedule_on{posted}))
    co_return -1;
  co_return 21;
}
} // namespace

int main() {
  bool posted = false;
  auto handle = child(posted).handle;
  handle.resume();
  if (!posted) {
    std::puts("CAORS_COROUTINE_NOT_POSTED");
    return 1;
  }
  if (handle.done())
    return 2;
  handle.resume();
  const bool ok = handle.done() && handle.promise().value == 21;
  handle.destroy();
  if (!ok)
    return 3;
  std::puts("CAORS_CHECK_PASSED");
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/execution/timer_service.h"
#include "caors/integration/await_job.h"
#include "caors/memory/tracking.h"

#include "caors/platform/environment.h"

#include <chrono>
#include <cstdlib>
#include <emscripten.h>
#include <optional>

namespace {
using namespace caors;

static_assert(!config::has_background_threads);

caors::tracking_resource queue_memory;
struct browser_host {
  manual_executor game{1, 1, queue_memory};
  manual_executor workers{0, 2, queue_memory};
  jobs::scheduler scheduler{executor_ref{workers}, 1, 1};
  caors::async_runtime runtime;
  std::optional<caors::join_handle<jobs::job_status>> observer;
  int value = 0;
};
std::optional<browser_host> host;

void fail(const char* reason) {
  EM_ASM(
      {
        document.body.dataset.caorsError = UTF8ToString($0);
        document.body.dataset.caorsStatus = "failed";
      },
      reason);
}

bool check_virtual_environment() {
  constexpr auto key = "CAORS_WEB_PROBE";
  auto absent = platform::read_environment(key);
  if (!absent || *absent || setenv(key, "virtual", 1) != 0)
    return false;
  auto value = platform::read_environment(key);
  return unsetenv(key) == 0 && value && *value && **value == "virtual";
}

bool check_timer_progress() {
  using namespace std::chrono_literals;
  unsigned calls{};
  manual_executor target{0, 2};
  timer_service timers{2};
  const auto now = timer_service::clock::now();
  for (int i = 0; i < 2; ++i) {
    if (!timers.schedule_at(now, executor_ref{target}, work_item{[&]() noexcept {
                              ++calls;
                              // 模拟超过单轮预算的同步节点。已经开始的回调仍须运行到返回。
                              const auto end = timer_service::clock::now() + 4ms;
                              while (timer_service::clock::now() < end) {
                              }
                            }}))
      return false;
  }
  target.close();
  if (timers.poll(1) != 1 || timers.poll() != 1 || calls || target.poll_for(0ms))
    return false;
  // 浏览器可能在第一次检查预算前挂起页面，允许空轮次，仍须保证有限推进。
  auto count = target.poll_for(2ms);
  if (count > 1 || calls != count)
    return false;
  return target.poll() == 2 - count && calls == 2 && target.state() == executor_state::stopped;
}

void check_release(void*) {
  const auto stats = queue_memory.statistics();
  if (stats.allocation_count == 0 || stats.allocation_count != stats.deallocation_count ||
      stats.bytes_in_use != 0) {
    fail("执行器队列仍有未释放的分配");
    return;
  }
  EM_ASM({ document.body.dataset.caorsStatus = "passed"; });
}

void resume_observer(void*) {
  if (host->game.poll_n(1) != 1 || !host->observer->ready() ||
      std::move(*host->observer).get() != jobs::job_status::succeeded || !host->runtime.drained() ||
      !host->scheduler.drained() || host->game.state() != executor_state::stopped ||
      host->workers.state() != executor_state::stopped) {
    fail("等待图的协程未成功恢复或关闭未排空");
    return;
  }
  host.reset();
  emscripten_async_call(check_release, nullptr, 0);
}

void finish_graph(void*) {
  if (host->workers.poll_n(1) != 1 || host->value != 42 || host->observer->ready()) {
    fail("后继未读取到前驱结果，或协程在作业队列内提前恢复");
    return;
  }
  emscripten_async_call(resume_observer, nullptr, 0);
}

void start_graph(void*) {
  if (host->workers.poll_n(1) != 1 || host->value != 21 || host->observer->ready()) {
    fail("首轮作业未遵守单节点预算");
    return;
  }
  emscripten_async_call(finish_graph, nullptr, 0);
}

void start_observer(void*) {
  if (host->game.poll_n(1) != 1 || host->observer->ready() || host->value != 0) {
    fail("协程未在图开始前挂起");
    return;
  }
  // 先关闭接纳，再跨宿主轮次验证已取得的许可仍可完成作业和恢复协程。
  host->runtime.close();
  host->scheduler.close();
  host->workers.close();
  host->game.close();
  emscripten_async_call(start_graph, nullptr, 0);
}
} // namespace

int main() {
  if (!check_virtual_environment() || !check_timer_progress()) {
    fail("虚拟环境隔离或定时任务推进失败");
    return 1;
  }
  host.emplace();
  jobs::job_graph_builder builder;
  const auto first = builder.add([](jobs::job_context&) noexcept { host->value = 21; });
  const auto second = builder.add([](jobs::job_context&) noexcept { host->value *= 2; });
  if (!builder.precede(first, second)) {
    fail("建立依赖失败");
    return 1;
  }
  auto graph = std::move(builder).build();
  if (!graph) {
    fail("构图失败");
    return 1;
  }
  auto run = host->scheduler.submit(*graph);
  if (!run) {
    fail("提交失败");
    return 1;
  }
  auto observer =
      host->runtime.root_scope().spawn(integration::await_job(*run), executor_ref{host->game});
  if (!observer || observer->ready() || host->value != 0) {
    fail("提交时未成功排队");
    return 1;
  }
  host->observer.emplace(std::move(*observer));
  emscripten_async_call(start_observer, nullptr, 0);
}

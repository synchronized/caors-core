// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/memory/tracking.h"

#include <emscripten.h>
#include <optional>

namespace {
using namespace caors;
using namespace caors::execution;

static_assert(!config::has_background_threads);

memory::tracking_resource queue_memory;
struct browser_host {
  manual_executor game{1, 1, queue_memory};
  manual_executor workers{0, 2, queue_memory};
  jobs::scheduler scheduler{executor_ref{workers}, 1, 1};
  async::async_runtime runtime;
  std::optional<async::join_handle<jobs::job_status>> observer;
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

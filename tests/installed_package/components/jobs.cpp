// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/jobs/parallel.h"

#include <array>

int main() {
  using namespace caors;
  execution::manual_executor queue{1};
  jobs::scheduler scheduler{execution::executor_ref{queue}};
  std::array<unsigned, 4> calls{};
  auto run =
      jobs::parallel_for(scheduler, calls.size(), 2, [&](std::size_t i) noexcept { ++calls[i]; });
  if (!run)
    return 1;
  queue.close();
  while (!scheduler.drained())
    if (queue.poll() == 0)
      return 2;
  if (run->status() != jobs::job_status::succeeded || calls != std::array<unsigned, 4>{1, 1, 1, 1})
    return 3;

  // 仅链接安装包的 Jobs 组件，检查三个新增入口都能被消费端调用。
  int count{};
  jobs::job_graph_builder builder;
  builder.add([&](jobs::job_context&) noexcept { ++count; });
  auto graph = std::move(builder).build();
  if (!graph)
    return 4;
  auto inline_status = jobs::execute_inline(*graph);
  if (!inline_status || *inline_status != jobs::job_status::succeeded || count != 1)
    return 5;
  jobs::scheduler manual{jobs::manual_drive};
  auto frame = manual.submit(*graph);
  if (!frame)
    return 6;
  auto executed = manual.pump(*frame, 1);
  return executed && *executed == 1 && count == 2 && frame->ready() && manual.drained() ? 0 : 7;
}

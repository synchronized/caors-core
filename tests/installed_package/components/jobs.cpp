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
  if (!executed || *executed != 1 || count != 2 || !frame->ready() || !manual.drained())
    return 7;
  jobs::job_graph_builder_for<int> typed;
  auto domain = typed.add_domain(jobs::job_affinity::required);
  if (!typed.add([&](jobs::job_context&, const int& increment) noexcept { count += increment; },
                 domain))
    return 8;
  auto plan = std::move(typed).build();
  execution::manual_executor worker{0};
  auto lane = worker.create_lane({1, 1, 1, 1});
  if (!plan || !lane)
    return 9;
  std::array bindings{jobs::job_domain_binding{domain, execution::executor_ref{**lane}}};
  auto pending =
      manual.submit(*plan, jobs::run_binding<int>::own(5), jobs::job_run_options{{}, bindings});
  if (!pending || worker.poll() != 1)
    return 10;
  return count == 7 && pending->ready() && manual.drained() ? 0 : 11;
}

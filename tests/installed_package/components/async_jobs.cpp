// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/erased_storage.h"
#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"
#include <array>
#include <functional>
#include <memory>
#include <span>

namespace {
using namespace caors;
using namespace caors::jobs;

struct frame {
  std::span<int> positions;
  int step;
  int& total;
};

// 每帧重绑数据，分片写入，全部就绪后才在宿主域归并。
bool update_frames() {
  manual_executor workers{0, 3};
  scheduler jobs{manual_drive};
  async_runtime runtime;
  job_graph_builder_for<frame> builder;
  auto domain = builder.add_domain(job_affinity::required);
  auto publish = builder.add([](job_context&, const frame& input) noexcept {
    for (int p : input.positions)
      input.total += p;
  });
  for (std::size_t start : {0u, 2u, 4u}) {
    auto shard = builder.add(
        [start](job_context&, const frame& input) noexcept {
          for (auto i = start; i < start + 2 && i < input.positions.size(); ++i)
            input.positions[i] += input.step;
        },
        domain);
    if (!shard || !builder.precede(*shard, publish))
      return false;
  }
  auto graph = std::move(builder).build();
  if (!graph)
    return false;
  std::array routes{job_domain_binding{domain, executor_ref{workers}}};
  // 分片借用已完成迁移的组件列，所有运行退役前保持存储地址稳定。
  using column = std::array<int, 5>;
  erased_storage staging;
  staging.emplace<column>(column{1, 2, 3, 4, 5});
  erased_storage active{std::move(staging)};
  if (staging.data() || !active.data())
    return false;
  auto& positions = *static_cast<column*>(active.data());
  for (int step : {2, -1}) {
    int total{};
    auto group = runtime.root_scope().make_child();
    auto job = integration::submit_job(group, jobs, *graph,
                                       run_binding<frame>::own(frame{positions, step, total}),
                                       {.domains = routes});
    if (!job)
      return false;
    group.close();
    const auto early = jobs.pump(4);
    workers.poll();
    jobs.pump(4);
    if (early || !group.empty() || !job->retired.ready() ||
        job->run.status() != job_status::succeeded || total != (step == 2 ? 25 : 20))
      return false;
  }
  return jobs.drained() && runtime.drained() && positions == column{2, 3, 4, 5, 6};
}

struct recording {
  bool invalid;
  std::array<int, 2>& commands;
  int& published;
};

// 独立录制 CPU 命令，失败时不发布半成品。图保留只移动的可调用对象。
bool record_commands() {
  scheduler jobs{manual_drive};
  async_runtime runtime;
  job_graph_builder_for<recording> builder;
  auto finish = builder.add([](job_context&, const recording& input) noexcept {
    input.published = input.commands[0] + input.commands[1];
  });
  for (std::size_t i = 0; i < 2; ++i) {
    auto node = builder.add([i, command = std::make_unique<int>(int(i) + 1)](
                                job_context& ctx, const recording& input) noexcept {
      if (input.invalid && i == 1)
        ctx.fail();
      else
        input.commands[i] = *command;
    });
    if (!builder.precede(node, finish))
      return false;
  }
  auto graph = std::move(builder).build();
  if (!graph)
    return false;
  for (bool invalid : {true, false}) {
    std::array<int, 2> commands{};
    int published{};
    recording input{invalid, commands, published};
    auto job = integration::submit_job(runtime.root_scope(), jobs, *graph,
                                       run_binding<recording>::borrow(std::cref(input)));
    if (!job)
      return false;
    jobs.pump(3);
    auto result = job->retired.try_get();
    if (!result || **result != (invalid ? job_status::failed : job_status::succeeded) ||
        commands[0] != 1 || published != (invalid ? 0 : 3))
      return false;
  }
  return jobs.drained() && runtime.drained();
}
} // namespace

int main() {
  if (!update_frames())
    return 7;
  if (!record_commands())
    return 8;
  using namespace caors;
  caors::manual_executor workers{1}, game{2};
  jobs::scheduler scheduler{caors::executor_ref{workers}};
  caors::async_runtime runtime;
  unsigned calls = 0;
  auto run = jobs::parallel_for(scheduler, 1, 1, [&](std::size_t) noexcept { ++calls; });
  if (!run)
    return 1;
  auto observer =
      runtime.root_scope().spawn(integration::await_job(*run), caors::executor_ref{game});
  if (!observer || game.poll() != 1 || observer->ready())
    return 2;
#if CAORS_HAS_EXCEPTIONS
  auto other =
      runtime.root_scope().spawn(integration::await_job(*run), caors::executor_ref{game});
  if (!other || game.poll() != 1 || !other->request_cancel() || game.poll() != 1 ||
      !other->cancelled() || run->ready())
    return 3;
#endif
  game.close();
  workers.close();
  if (workers.poll() != 1 || !run->ready() || calls != 1 || observer->ready())
    return 4;
  if (game.poll() != 1 || !observer->ready() || !runtime.drained() || !scheduler.drained())
    return 5;
  return std::move(*observer).get() == jobs::job_status::succeeded ? 0 : 6;
}

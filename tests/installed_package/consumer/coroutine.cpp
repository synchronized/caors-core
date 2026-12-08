// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"

#include <memory_resource>

namespace {
caors::async::task<int> switch_once(caors::async::frame_resource,
                                    caors::execution::executor_ref target,
                                    caors::async::shared_operation<int> input) {
  if (co_await caors::async::schedule_on{target})
    co_return *(co_await input);
  co_return 0;
}
} // namespace

int main() {
  using namespace caors::execution;
  manual_executor start{1, 0}, target{0, 1};
  std::pmr::unsynchronized_pool_resource frames;
  caors::async::async_runtime runtime;
  auto input = caors::async::make_completion<int>(runtime);
  if (!input)
    return 1;
  auto joined = runtime.root_scope().spawn(switch_once(frames, executor_ref{target}, input->second),
                                           executor_ref{start});
  if (!joined || start.poll() != 1 || target.poll() != 1 || joined->ready() ||
      !input->first.try_set_value(9) || target.poll() != 1)
    return 1;
  if (!runtime.drained() || std::move(*joined).get() != 9)
    return 1;
  manual_executor jobs_queue{1, 2};
  caors::jobs::scheduler scheduler{executor_ref{jobs_queue}};
  int value{};
  auto run = caors::jobs::parallel_for(scheduler, 1, 1, [&](std::size_t) noexcept { value = 42; });
  if (!run)
    return 1;
  auto observed =
      runtime.root_scope().spawn(caors::integration::await_job(*run), executor_ref{jobs_queue});
  if (!observed)
    return 1;
  while (!runtime.drained() || !scheduler.drained())
    jobs_queue.poll();
  return std::move(*observed).get() == caors::jobs::job_status::succeeded && value == 42 ? 0 : 1;
}

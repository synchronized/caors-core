// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"
#include "caors/integration/await_job.h"
#include "caors/jobs/parallel.h"

int main() {
  using namespace caors;
  execution::manual_executor workers{1}, game{2};
  jobs::scheduler scheduler{execution::executor_ref{workers}};
  async::async_runtime runtime;
  unsigned calls = 0;
  auto run = jobs::parallel_for(scheduler, 1, 1, [&](std::size_t) noexcept { ++calls; });
  if (!run)
    return 1;
  auto observer =
      runtime.root_scope().spawn(integration::await_job(*run), execution::executor_ref{game});
  if (!observer || game.poll() != 1 || observer->ready())
    return 2;
#if CAORS_HAS_EXCEPTIONS
  auto other =
      runtime.root_scope().spawn(integration::await_job(*run), execution::executor_ref{game});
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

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
  return run->status() == jobs::job_status::succeeded &&
                 calls == std::array<unsigned, 4>{1, 1, 1, 1}
             ? 0
             : 3;
}

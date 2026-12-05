// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/completion.h"
#include "caors/execution/manual_executor.h"

namespace {
caors::async::task<int> switch_once(caors::execution::executor_ref target,
                                   caors::async::shared_operation<int> input) {
  if (co_await caors::async::schedule_on{target})
    co_return *(co_await input);
  co_return 0;
}
} // namespace

int main() {
  using namespace caors::execution;
  manual_executor start{1, 0}, target{0, 1};
  caors::async::async_runtime runtime;
  auto input = caors::async::make_completion<int>(runtime);
  if (!input)
    return 1;
  auto joined = runtime.root_scope().spawn(switch_once(executor_ref{target}, input->second), executor_ref{start});
  if (!joined || start.poll() != 1 || target.poll() != 1 || joined->ready() ||
      !input->first.try_set_value(9) || target.poll() != 1)
    return 1;
  return runtime.drained() && std::move(*joined).get() == 9 ? 0 : 1;
}

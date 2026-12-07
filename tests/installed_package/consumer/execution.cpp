// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

int main() {
  caors::execution::manual_executor queue{1};
  auto permit = queue.reserve_continuation();
  if (!permit)
    return 1;
  int value{};
  auto accepted = queue.try_post(caors::execution::work_item{[&]() noexcept { value = 7; }});
  queue.close();
  auto resumed = permit->try_post(caors::execution::work_item{[&]() noexcept { ++value; }});
  return accepted && resumed && queue.poll() == 2 && value == 8 &&
                 queue.state() == caors::execution::executor_state::stopped
             ? 0
             : 1;
}

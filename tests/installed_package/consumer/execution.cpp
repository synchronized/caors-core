// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

int main() {
  caors::execution::manual_executor queue{1, 0};
  int value{};
  auto accepted = queue.try_post(caors::execution::work_item{[&]() noexcept { value = 7; }});
  return accepted && queue.poll() == 1 && value == 7 ? 0 : 1;
}

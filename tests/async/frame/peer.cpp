// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "task_probe.h"

namespace frame_probe {

task peer_child(executor_ref target, lifetime, int& phase) {
  phase = 1;
  if (co_await switch_to{target})
    phase = 2;
}

} // namespace frame_probe

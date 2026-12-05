// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/async/runtime.h"

namespace frame_probe {
using namespace caors::execution;
using task = caors::async::task<void>;
using switch_to = caors::async::schedule_on;
struct lifetime {
  int* destructions;
  explicit lifetime(int& count) noexcept : destructions(&count) {}
  lifetime(lifetime&& other) noexcept : destructions(std::exchange(other.destructions, nullptr)) {}
  ~lifetime() {
    if (destructions)
      ++*destructions;
  }
};

task peer_child(executor_ref target, lifetime parameter, int& phase);
} // namespace frame_probe

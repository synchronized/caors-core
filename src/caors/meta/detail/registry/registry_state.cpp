// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry_state.h"

namespace caors::meta::detail {
build_diagnostic registry_state::freeze() {
  if (frozen.load(std::memory_order_relaxed))
    return {};
  if (auto status = build_index(index, types, resource); status.cause.failed())
    return status;
  frozen.store(true, std::memory_order_release);
  return {};
}
} // namespace caors::meta::detail

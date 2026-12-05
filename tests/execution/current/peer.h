// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/current.h"

namespace execution_probe {

enum class admission { outside, available, full, closed };

namespace {
admission observe_executor() noexcept {
  const auto executor = caors::execution::current_executor();
  if (!executor)
    return admission::outside;
  const auto permit = executor->reserve_continuation();
  if (permit)
    return admission::available;
  return permit.error() == caors::execution::submit_error::closed ? admission::closed
                                                                  : admission::full;
}
} // namespace

admission peer_executor() noexcept;
std::optional<caors::execution::worker_info> peer_worker() noexcept;

} // namespace execution_probe

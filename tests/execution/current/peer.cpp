// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "peer.h"

namespace execution_probe {

admission peer_executor() noexcept { return observe_executor(); }
std::optional<caors::worker_info> peer_worker() noexcept {
  return caors::current_worker();
}

} // namespace execution_probe

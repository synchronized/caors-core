// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/background/service.h"
#include "caors/execution/manual_executor.h"

int main() {
  caors::manual_executor queue{1};
  caors::background::operation ops[]{
      {{1, 1},
       1,
       1,
       [](std::span<const std::byte>, std::span<std::byte>) noexcept
           -> caors::result<std::size_t, std::uint32_t> { return 0; }}};
  caors::background::service service{caors::executor_ref{queue}, ops, 128};
  service.close();
  return service.drained() ? 0 : 1;
}

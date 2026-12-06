// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include <cstdio>

namespace p01 {
unsigned host_calls() noexcept;
}

extern "C" void plugin_cpp_pair();
extern "C" void plugin_caors_pair();

int main() {
  const auto before = caors::base::statistics({});
  const auto host_start = p01::host_calls();
  plugin_cpp_pair();
  const auto intercepted = p01::host_calls() - host_start;
  const auto after_cpp = caors::base::statistics({});
  plugin_caors_pair();
  const auto after_direct = caors::base::statistics({});
  std::printf("plugin_cpp_host_calls=%u plugin_cpp_runtime_allocations=%zu "
              "explicit_runtime_allocations=%zu\n",
              intercepted, after_cpp.allocation_count - before.allocation_count,
              after_direct.allocation_count - after_cpp.allocation_count);
  const auto cpp_allocations = after_cpp.allocation_count - before.allocation_count;
#ifdef P01_PLUGIN_OPT_IN
  const bool cpp_route_ok = cpp_allocations == 1;
#else
  const bool cpp_route_ok = cpp_allocations == intercepted;
#endif
  return cpp_route_ok && intercepted <= 1 &&
                 after_cpp.deallocation_count - before.deallocation_count == cpp_allocations &&
                 after_direct.allocation_count == after_cpp.allocation_count + 1 &&
                 after_direct.deallocation_count == after_cpp.deallocation_count + 1 &&
                 after_direct.live_bytes == before.live_bytes
             ? 0
             : 1;
}

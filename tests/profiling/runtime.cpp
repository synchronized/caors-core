// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/execution/manual_executor.h>

#if defined(TRACY_ENABLE) || defined(CAORS_PROFILE_TRACY)
#error "Profiling definitions leaked into a runtime consumer"
#endif

int main() {
  caors::manual_executor executor{1};
  if (!executor.try_post(caors::work_item{[]() noexcept {}}))
    return 1;
  return executor.poll() != 1;
}

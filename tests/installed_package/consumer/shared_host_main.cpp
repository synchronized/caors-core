// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/version.h"

#ifdef CAORS_TEST_SHARED_RUNTIME
#include "caors/memory/resource/default_resource.h"
extern "C" void* caors_host_resource();
#endif

extern "C" int caors_host_version();
int main() {
#ifdef CAORS_TEST_SHARED_RUNTIME
  if (caors_host_resource() != &caors::memory::default_resource())
    return 1;
#endif
  return caors_host_version() == caors::k_version.minor ? 0 : 1;
}

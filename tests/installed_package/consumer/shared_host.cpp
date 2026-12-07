// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource/default_resource.h"
#include "caors/version.h"

#if defined(_WIN32)
#define CAORS_CONSUMER_EXPORT __declspec(dllexport)
#else
#define CAORS_CONSUMER_EXPORT __attribute__((visibility("default")))
#endif
extern "C" CAORS_CONSUMER_EXPORT int caors_host_version() { return caors::get_version().minor; }
extern "C" CAORS_CONSUMER_EXPORT void* caors_host_resource() {
  return &caors::memory::default_resource();
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#if defined(CAORS_TEST_ANDROID)
#include <caors/platform/cpu_features.h>
#include <caors/platform/detection.h>
#include <caors/platform/system_info.h>
#include <caors/platform/virtual_memory.h>

static_assert(CAORS_PLATFORM_ANDROID && CAORS_PLATFORM_LINUX_KERNEL && !CAORS_PLATFORM_LINUX,
              "Android must keep its distinct OS identity");
static_assert(CAORS_PLATFORM_POSIX && CAORS_PLATFORM_MOBILE && !CAORS_PLATFORM_DESKTOP,
              "Android must keep its mobile platform classification");
#endif

extern "C" int sample_value(int index);

int main() {
#if defined(CAORS_TEST_ANDROID)
  const auto page = caors::page_size();
  const auto count = caors::available_processor_count();
  if (!page || !count || *count == 0)
    return 2;
#if CAORS_ARCH_ARM64
  if (caors::query_support(caors::cpu_feature::neon) != caors::support_status::supported)
    return 3;
#endif
  auto region = caors::virtual_region::reserve(*page);
  if (!region || !region->commit(0, *page))
    return 4;
  region->data()[0] = std::byte{42};
  if (!region->decommit(0, *page) || !region->commit(0, *page) ||
      region->data()[0] != std::byte{} || !region->release())
    return 5;
#endif
  return sample_value(1) == 42 ? 0 : 1;
}

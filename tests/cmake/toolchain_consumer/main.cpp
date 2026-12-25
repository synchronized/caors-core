// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#if defined(CAORS_TEST_ANDROID)
#include <caors/platform/detection.h>
static_assert(CAORS_PLATFORM_ANDROID && CAORS_PLATFORM_LINUX_KERNEL && !CAORS_PLATFORM_LINUX,
              "Android must keep its distinct OS identity");
static_assert(CAORS_PLATFORM_POSIX && CAORS_PLATFORM_MOBILE && !CAORS_PLATFORM_DESKTOP,
              "Android must keep its mobile platform classification");
#endif

extern "C" int sample_value(int index);

int main() { return sample_value(1) == 42 ? 0 : 1; }

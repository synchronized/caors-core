// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#if defined(__APPLE__)
#include <TargetConditionals.h>
// Darwin 也包含尚未单独分类的 Apple 目标，保留其系统 API 调用约定。
#define CAORS_PLATFORM_DARWIN 1
#else
#define CAORS_PLATFORM_DARWIN 0
#endif

// 各目标宏可用于 #if；未知目标保持可编译。
#if defined(__EMSCRIPTEN__)
#define CAORS_PLATFORM_ID 1
#elif defined(_WIN32)
#define CAORS_PLATFORM_ID 2
#elif defined(__ANDROID__)
#define CAORS_PLATFORM_ID 3
#elif defined(__linux__)
#define CAORS_PLATFORM_ID 4
#elif CAORS_PLATFORM_DARWIN && TARGET_OS_IOS
#define CAORS_PLATFORM_ID 5
#elif CAORS_PLATFORM_DARWIN && TARGET_OS_OSX
#define CAORS_PLATFORM_ID 6
#else
#define CAORS_PLATFORM_ID 0
#endif

#define CAORS_PLATFORM_UNKNOWN (CAORS_PLATFORM_ID == 0)
#define CAORS_PLATFORM_WEB (CAORS_PLATFORM_ID == 1)
#define CAORS_PLATFORM_WINDOWS (CAORS_PLATFORM_ID == 2)
#define CAORS_PLATFORM_ANDROID (CAORS_PLATFORM_ID == 3)
#define CAORS_PLATFORM_LINUX (CAORS_PLATFORM_ID == 4)
#define CAORS_PLATFORM_IOS (CAORS_PLATFORM_ID == 5)
#define CAORS_PLATFORM_MACOS (CAORS_PLATFORM_ID == 6)

#define CAORS_PLATFORM_APPLE (CAORS_PLATFORM_MACOS || CAORS_PLATFORM_IOS)
// 仅表示内核家族。用户态接口仍须分别核对 libc、头文件和目标 API 级别。
#define CAORS_PLATFORM_LINUX_KERNEL (CAORS_PLATFORM_LINUX || CAORS_PLATFORM_ANDROID)
#define CAORS_PLATFORM_POSIX (CAORS_PLATFORM_LINUX_KERNEL || CAORS_PLATFORM_APPLE)
#define CAORS_PLATFORM_DESKTOP                                                                     \
  (CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_LINUX || CAORS_PLATFORM_MACOS)
#define CAORS_PLATFORM_MOBILE (CAORS_PLATFORM_ANDROID || CAORS_PLATFORM_IOS)

#if defined(__wasm64__)
#define CAORS_ARCH_ID 1
#elif defined(__wasm32__)
#define CAORS_ARCH_ID 2
#elif defined(_M_ARM64) || defined(__aarch64__)
#define CAORS_ARCH_ID 3
#elif defined(_M_ARM) || defined(__arm__)
#define CAORS_ARCH_ID 4
#elif defined(_M_X64) || defined(__x86_64__)
#define CAORS_ARCH_ID 5
#elif defined(_M_IX86) || defined(__i386__)
#define CAORS_ARCH_ID 6
#elif defined(__riscv) && __riscv_xlen == 64
#define CAORS_ARCH_ID 7
#elif defined(__riscv) && __riscv_xlen == 32
#define CAORS_ARCH_ID 8
#else
#define CAORS_ARCH_ID 0
#endif

#define CAORS_ARCH_UNKNOWN (CAORS_ARCH_ID == 0)
#define CAORS_ARCH_WASM64 (CAORS_ARCH_ID == 1)
#define CAORS_ARCH_WASM32 (CAORS_ARCH_ID == 2)
#define CAORS_ARCH_ARM64 (CAORS_ARCH_ID == 3)
#define CAORS_ARCH_ARM32 (CAORS_ARCH_ID == 4)
#define CAORS_ARCH_X86_64 (CAORS_ARCH_ID == 5)
#define CAORS_ARCH_X86 (CAORS_ARCH_ID == 6)
#define CAORS_ARCH_RISCV64 (CAORS_ARCH_ID == 7)
#define CAORS_ARCH_RISCV32 (CAORS_ARCH_ID == 8)

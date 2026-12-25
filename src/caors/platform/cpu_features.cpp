// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/cpu_features.h"

#include "caors/platform/detection.h"

#include <array>

#if CAORS_PLATFORM_WINDOWS
#include <windows.h>
#elif CAORS_PLATFORM_LINUX_KERNEL && (CAORS_ARCH_ARM32 || CAORS_ARCH_ARM64)
#include <asm/hwcap.h>
#include <sys/auxv.h>
#endif

namespace caors {
namespace {

[[maybe_unused]] constexpr support_status support(bool enabled) noexcept {
  return enabled ? support_status::supported : support_status::unsupported;
}

support_status detect_support(cpu_feature feature) noexcept {
  switch (feature) {
  case cpu_feature::sse2:
  case cpu_feature::avx:
  case cpu_feature::avx2:
#if CAORS_ARCH_X86 || CAORS_ARCH_X86_64
#if CAORS_PLATFORM_WINDOWS
    if (feature == cpu_feature::sse2) {
      return support(IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE) != 0);
    }
#if defined(PF_AVX2_INSTRUCTIONS_AVAILABLE) && defined(PF_AVX_INSTRUCTIONS_AVAILABLE)
    // 系统同时检查处理器和可用寄存器状态，旧系统可能无法识别查询编号。
    if (IsProcessorFeaturePresent(feature == cpu_feature::avx ? PF_AVX_INSTRUCTIONS_AVAILABLE
                                                              : PF_AVX2_INSTRUCTIONS_AVAILABLE)) {
      return support_status::supported;
    }
#endif
    return support_status::unknown;
#elif defined(__GNUC__) || defined(__clang__)
    // 编译器的运行时探测包含 OSXSAVE/XCR0；本翻译单元无需启用 AVX。
    __builtin_cpu_init();
    if (feature == cpu_feature::sse2) {
      return support(__builtin_cpu_supports("sse2"));
    }
    return support(feature == cpu_feature::avx ? __builtin_cpu_supports("avx")
                                               : __builtin_cpu_supports("avx2"));
#else
    return support_status::unknown;
#endif
#else
    return CAORS_ARCH_UNKNOWN ? support_status::unknown : support_status::unsupported;
#endif
  case cpu_feature::neon:
#if CAORS_PLATFORM_LINUX_KERNEL && CAORS_ARCH_ARM64
    return support((getauxval(AT_HWCAP) & HWCAP_ASIMD) != 0);
#elif CAORS_PLATFORM_LINUX_KERNEL && CAORS_ARCH_ARM32
    return support((getauxval(AT_HWCAP) & HWCAP_NEON) != 0);
#elif CAORS_PLATFORM_WINDOWS && (CAORS_ARCH_ARM32 || CAORS_ARCH_ARM64)
    return support(IsProcessorFeaturePresent(PF_ARM_NEON_INSTRUCTIONS_AVAILABLE) != 0);
#elif defined(__ARM_NEON) || defined(__ARM_NEON__)
    return support_status::supported;
#elif CAORS_ARCH_ARM32 || CAORS_ARCH_ARM64 || CAORS_ARCH_UNKNOWN
    return support_status::unknown;
#else
    return support_status::unsupported;
#endif
  case cpu_feature::wasm_simd128:
#if defined(__wasm_simd128__)
    return support_status::supported;
#else
    return support_status::unsupported;
#endif
  }
  return support_status::unknown;
}

} // namespace

support_status query_support(cpu_feature feature) noexcept {
  static const std::array features{
      detect_support(cpu_feature::sse2), detect_support(cpu_feature::avx),
      detect_support(cpu_feature::avx2), detect_support(cpu_feature::neon),
      detect_support(cpu_feature::wasm_simd128)};
  const auto index = static_cast<std::size_t>(feature);
  return index < features.size() ? features[index] : support_status::unknown;
}

} // namespace caors

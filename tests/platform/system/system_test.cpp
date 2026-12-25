// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform.h"

#include <bit>
#include <catch2/catch_all.hpp>
#include <vector>

#if CAORS_PLATFORM_LINUX_KERNEL
#include <sched.h>
#include <unistd.h>
#if CAORS_ARCH_ARM32 || CAORS_ARCH_ARM64
#include <asm/hwcap.h>
#include <sys/auxv.h>
#endif
#elif CAORS_PLATFORM_WINDOWS
#include <windows.h>
#endif

using namespace caors;

static_assert(pointer_bits == sizeof(void*) * CHAR_BIT);
static_assert(native_endian == std::endian::native);
#if defined(__ANDROID__)
static_assert(target_os == operating_system::android);
static_assert(CAORS_PLATFORM_LINUX_KERNEL && CAORS_PLATFORM_ANDROID && !CAORS_PLATFORM_LINUX);
static_assert(CAORS_PLATFORM_POSIX && CAORS_PLATFORM_MOBILE && !CAORS_PLATFORM_DESKTOP);
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
static_assert(CAORS_PLATFORM_LINUX_KERNEL && CAORS_PLATFORM_LINUX && !CAORS_PLATFORM_ANDROID);
static_assert(CAORS_PLATFORM_POSIX && CAORS_PLATFORM_DESKTOP && !CAORS_PLATFORM_MOBILE);
#else
static_assert(!CAORS_PLATFORM_LINUX_KERNEL);
#endif

#if defined(__EMSCRIPTEN__)
static_assert(target_os == operating_system::web && target_compiler == compiler::clang);
static_assert(target_stdlib == standard_library::libcxx);
static_assert(target_arch == architecture::wasm32 || target_arch == architecture::wasm64);
static_assert(!caors::config::has_dynamic_libraries && !caors::config::has_background_threads);
#elif defined(_WIN32)
static_assert(target_os == operating_system::windows);
#if defined(_MSC_VER)
static_assert(target_abi == cpp_abi::msvc && target_stdlib == standard_library::msvc_stl);
#if defined(__clang__)
static_assert(target_compiler == compiler::clang);
#else
static_assert(target_compiler == compiler::msvc);
#endif
#endif
#elif defined(__linux__) && !defined(__ANDROID__)
static_assert(target_os == operating_system::linux_os && target_abi == cpp_abi::itanium);
#if defined(__clang__)
static_assert(target_compiler == compiler::clang);
#elif defined(__GNUC__)
static_assert(target_compiler == compiler::gcc);
#endif
#endif
#if defined(__x86_64__) || defined(_M_X64)
static_assert(target_arch == architecture::x86_64);
#endif

TEST_CASE("平台查询返回当前目标的页大小与可用处理器快照", "[platform]") {
  const auto page = page_size();
  const auto count = available_processor_count();
#if CAORS_PLATFORM_WEB
  REQUIRE(page);
  CHECK(*page == 65536);
  REQUIRE(count);
  CHECK(*count == 1);
#elif CAORS_PLATFORM_LINUX_KERNEL
  REQUIRE(page);
  CHECK(*page == static_cast<std::size_t>(sysconf(_SC_PAGESIZE)));
  REQUIRE(count);
  cpu_set_t mask{};
  if (sched_getaffinity(getpid(), sizeof(mask), &mask) == 0) {
    CHECK(*count == static_cast<unsigned>(CPU_COUNT(&mask)));
  }
#elif CAORS_PLATFORM_WINDOWS
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  REQUIRE(page);
  CHECK(*page == info.dwPageSize);
  if (GetActiveProcessorGroupCount() == 1) {
    DWORD_PTR allowed{}, system{};
    REQUIRE(GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system));
    REQUIRE(count);
    CHECK(*count == static_cast<unsigned>(std::popcount(allowed)));
  } else {
    REQUIRE_FALSE(count);
    CHECK(count.error() == std::errc::not_supported);
  }
#else
  if (page) {
    CHECK(*page > 0);
  } else {
    CHECK(page.error());
  }
#endif
}

TEST_CASE("指令集按架构和系统状态判断", "[platform]") {
  using enum support_status;
  CHECK(query_support(static_cast<cpu_feature>(99)) == unknown);
#if CAORS_ARCH_X86 || CAORS_ARCH_X86_64
  CHECK(query_support(cpu_feature::neon) == unsupported);
  CHECK(query_support(cpu_feature::wasm_simd128) == unsupported);
  if (query_support(cpu_feature::avx2) == supported) {
    CHECK(query_support(cpu_feature::avx) == supported);
  }
#if CAORS_ARCH_X86_64
  CHECK(query_support(cpu_feature::sse2) == supported);
#endif
#elif CAORS_PLATFORM_LINUX_KERNEL && (CAORS_ARCH_ARM32 || CAORS_ARCH_ARM64)
#if CAORS_ARCH_ARM64
  constexpr auto neon_bit = HWCAP_ASIMD;
#else
  constexpr auto neon_bit = HWCAP_NEON;
#endif
  const bool neon = (getauxval(AT_HWCAP) & neon_bit) != 0;
  CHECK(query_support(cpu_feature::neon) == (neon ? supported : unsupported));
#elif CAORS_PLATFORM_WEB
  CHECK(query_support(cpu_feature::avx) == unsupported);
#ifdef __wasm_simd128__
  CHECK(query_support(cpu_feature::wasm_simd128) == supported);
#else
  CHECK(query_support(cpu_feature::wasm_simd128) == unsupported);
#endif
#endif
}

#if CAORS_PLATFORM_WINDOWS
TEST_CASE("限制进程亲和性后可用处理器数量随之更新", "[platform]") {
  if (GetActiveProcessorGroupCount() != 1) {
    return;
  }
  const auto process = GetCurrentProcess();
  DWORD_PTR original{}, system{};
  REQUIRE(GetProcessAffinityMask(process, &original, &system));
  REQUIRE(original != 0);
  const auto first_cpu = DWORD_PTR{1} << std::countr_zero(original);
  REQUIRE(SetProcessAffinityMask(process, first_cpu));
  // 在断言前恢复，避免后续用例继承缩小后的掩码。
  const auto narrowed = available_processor_count();
  REQUIRE(SetProcessAffinityMask(process, original));
  REQUIRE(narrowed);
  CHECK(*narrowed == 1);
}
#endif

TEST_CASE("系统熵接受空区间并尊重跨批次请求的边界", "[platform]") {
  REQUIRE(secure_random({}));
#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_WEB || CAORS_PLATFORM_POSIX
  std::vector<std::byte> storage(65539, std::byte{0xa5});
  REQUIRE(secure_random(std::span{storage}.subspan(1, 65537)));
  CHECK(storage.front() == std::byte{0xa5});
  CHECK(storage.back() == std::byte{0xa5});
#endif
}

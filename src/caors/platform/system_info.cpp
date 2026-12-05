// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/system_info.h"

#include "caors/platform/detection.h"

#if CAORS_PLATFORM_WINDOWS
#include <bit>
#include <windows.h>
#elif CAORS_PLATFORM_POSIX
#include <cerrno>
#include <unistd.h>
#if CAORS_PLATFORM_LINUX
#include <limits>
#include <sched.h>
#endif
#endif

namespace caors::platform {
namespace {

result<std::size_t, std::error_code> read_page_size() noexcept {
#if CAORS_PLATFORM_WEB
  // WebAssembly 线性内存按 64 KiB 页增长，与浏览器宿主的虚拟内存无关。
  return std::size_t{65536};
#elif CAORS_PLATFORM_WINDOWS
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  return static_cast<std::size_t>(info.dwPageSize);
#elif CAORS_PLATFORM_POSIX
  errno = 0;
  const long bytes = sysconf(_SC_PAGESIZE);
  if (bytes > 0) {
    return static_cast<std::size_t>(bytes);
  }
  if (errno != 0) {
    return unexpected{std::error_code{errno, std::generic_category()}};
  }
  return unexpected{std::make_error_code(std::errc::not_supported)};
#else
  return unexpected{std::make_error_code(std::errc::not_supported)};
#endif
}

} // namespace

result<std::size_t, std::error_code> page_size() noexcept {
  static const auto size = read_page_size();
  return size;
}

result<unsigned, std::error_code> available_processor_count() noexcept {
#if CAORS_PLATFORM_WEB
  return 1U;
#elif CAORS_PLATFORM_WINDOWS
  // 多组机器上的单个 DWORD_PTR 不能表示整个进程的可用范围。
  if (GetActiveProcessorGroupCount() > 1) {
    return unexpected{std::make_error_code(std::errc::not_supported)};
  }
  DWORD_PTR allowed{}, system{};
  if (!GetProcessAffinityMask(GetCurrentProcess(), &allowed, &system)) {
    return unexpected{std::error_code{static_cast<int>(GetLastError()), std::system_category()}};
  }
  if (allowed == 0) {
    return unexpected{std::make_error_code(std::errc::not_supported)};
  }
  return static_cast<unsigned>(std::popcount(allowed));
#elif CAORS_PLATFORM_LINUX
  // 内核掩码按可能的 CPU 编号分配，所需大小可大于 CPU_SETSIZE。
  for (int capacity = CPU_SETSIZE; capacity <= std::numeric_limits<int>::max() / 2; capacity *= 2) {
    const auto bytes = CPU_ALLOC_SIZE(static_cast<std::size_t>(capacity));
    auto* mask = CPU_ALLOC(static_cast<std::size_t>(capacity));
    if (!mask) {
      return unexpected{std::make_error_code(std::errc::not_enough_memory)};
    }
    const int rc = sched_getaffinity(getpid(), bytes, mask);
    const int code = errno;
    const int count = rc == 0 ? CPU_COUNT_S(bytes, mask) : 0;
    CPU_FREE(mask);
    if (rc == 0 && count > 0) {
      return static_cast<unsigned>(count);
    }
    if (rc == 0 || code != EINVAL) {
      return unexpected{std::error_code{rc == 0 ? ENODEV : code, std::generic_category()}};
    }
  }
  return unexpected{std::make_error_code(std::errc::value_too_large)};
#else
  return unexpected{std::make_error_code(std::errc::not_supported)};
#endif
}

} // namespace caors::platform

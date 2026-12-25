// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/virtual_memory_native.h"

#include "caors/platform/detection.h"
#include "caors/platform/system_info.h"
#include "caors/platform/virtual_memory.h"

#if CAORS_PLATFORM_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif CAORS_PLATFORM_LINUX_KERNEL
#include <cerrno>
#include <sys/mman.h>
#endif

namespace caors {
result<std::size_t, std::error_code> allocation_granularity() noexcept {
#if CAORS_PLATFORM_WINDOWS
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  return static_cast<std::size_t>(info.dwAllocationGranularity);
#else
  return detail::vm_page_size();
#endif
}

namespace detail {
result<std::size_t, std::error_code> vm_page_size() noexcept {
#if CAORS_PLATFORM_WINDOWS || CAORS_PLATFORM_LINUX_KERNEL
  return page_size();
#else
  return unexpected{std::make_error_code(std::errc::not_supported)};
#endif
}

result<std::byte*, std::error_code> vm_reserve([[maybe_unused]] std::size_t bytes) noexcept {
#if CAORS_PLATFORM_WINDOWS
  auto ptr = VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_NOACCESS);
  if (!ptr)
    return unexpected{std::error_code(static_cast<int>(GetLastError()), std::system_category())};
  return static_cast<std::byte*>(ptr);
#elif CAORS_PLATFORM_LINUX_KERNEL
  auto ptr = mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (ptr == MAP_FAILED)
    return unexpected{std::error_code(errno, std::generic_category())};
  return static_cast<std::byte*>(ptr);
#else
  return unexpected{std::make_error_code(std::errc::not_supported)};
#endif
}

std::error_code vm_commit([[maybe_unused]] std::byte* start,
                          [[maybe_unused]] std::size_t bytes) noexcept {
#if CAORS_PLATFORM_WINDOWS
  if (!VirtualAlloc(start, bytes, MEM_COMMIT, PAGE_READWRITE))
    return {static_cast<int>(GetLastError()), std::system_category()};
#elif CAORS_PLATFORM_LINUX_KERNEL
  if (mprotect(start, bytes, PROT_READ | PROT_WRITE) != 0)
    return {errno, std::generic_category()};
#else
  return std::make_error_code(std::errc::not_supported);
#endif
  return {};
}

std::error_code vm_decommit([[maybe_unused]] std::byte* start,
                            [[maybe_unused]] std::size_t bytes) noexcept {
#if CAORS_PLATFORM_WINDOWS
  if (!VirtualFree(start, bytes, MEM_DECOMMIT))
    return {static_cast<int>(GetLastError()), std::system_category()};
#elif CAORS_PLATFORM_LINUX_KERNEL
  // 撤权成功而丢弃失败时，目标页已不可访问。所有者须停止后续页操作。
  if (mprotect(start, bytes, PROT_NONE) != 0 || madvise(start, bytes, MADV_DONTNEED) != 0)
    return {errno, std::generic_category()};
#else
  return std::make_error_code(std::errc::not_supported);
#endif
  return {};
}

std::error_code vm_release([[maybe_unused]] std::byte* base,
                           [[maybe_unused]] std::size_t size) noexcept {
#if CAORS_PLATFORM_WINDOWS
  if (!VirtualFree(base, 0, MEM_RELEASE))
    return {static_cast<int>(GetLastError()), std::system_category()};
#elif CAORS_PLATFORM_LINUX_KERNEL
  if (munmap(base, size) != 0)
    return {errno, std::generic_category()};
#else
  return std::make_error_code(std::errc::not_supported);
#endif
  return {};
}
} // namespace detail
} // namespace caors

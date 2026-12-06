// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "heap_upstream.h"

#include "../../detail/process_lifetime.h"
#include "caors/config.h"

#include <algorithm>
#include <cstdlib>
#include <new>
#ifdef _WIN32
#include <malloc.h>
#endif

#ifdef CAORS_P01_FAULT_INJECTION
namespace p01 {
bool fail_raw_allocation() noexcept;
}
#endif

namespace caors::base::detail {
namespace {
class native_resource final : public std::pmr::memory_resource {
  void* do_allocate(std::size_t bytes, std::size_t alignment) override {
#ifdef CAORS_P01_FAULT_INJECTION
    if (p01::fail_raw_allocation())
      throw std::bad_alloc{};
#endif
    bytes = std::max(bytes, std::size_t{1});
    alignment = std::max(alignment, alignof(void*));
#ifdef _WIN32
    if (void* ptr = _aligned_malloc(bytes, alignment))
      return ptr;
#else
    void* ptr = nullptr;
    if (posix_memalign(&ptr, alignment, bytes) == 0)
      return ptr;
#endif
#if CAORS_HAS_EXCEPTIONS
    throw std::bad_alloc{};
#else
    std::abort();
#endif
  }

  void do_deallocate(void* ptr, std::size_t, std::size_t) override {
#ifdef _WIN32
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
  }

  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override {
    return this == &other;
  }
};
} // namespace

std::pmr::memory_resource& heap_upstream() noexcept {
  return caors::detail::process_lifetime_instance<native_resource>();
}
} // namespace caors::base::detail

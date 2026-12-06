// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/base/heap.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string_view>
#if defined(_WIN32)
#include <malloc.h>
#endif

namespace {
enum class host_mode { inactive, independent, route };
thread_local host_mode mode{};
thread_local unsigned depth{};
thread_local unsigned max_depth{};
thread_local unsigned calls{};

void* host_allocate(std::size_t size, std::size_t alignment) {
  if (mode != host_mode::inactive) {
    ++calls;
    ++depth;
    max_depth = std::max(max_depth, depth);
    if (mode == host_mode::route) {
      // 第二次进入即报告回调环，避免耗尽进程栈。
      if (depth == 2) {
        --depth;
        throw std::bad_alloc{};
      }
      try {
        void* block = caors::base::allocate(size, alignment);
        // 若将来后端能完成分配，立即按原协议释放并报告假设已改变。
        caors::base::deallocate(block);
        std::_Exit(3);
      } catch (...) {
        --depth;
        throw;
      }
    }
    --depth;
  }
  size = std::max(size, std::size_t{1});
  alignment = std::max(alignment, alignof(void*));
#if defined(_WIN32)
  if (void* block = _aligned_malloc(size, alignment))
    return block;
#else
  void* block{};
  if (posix_memalign(&block, alignment, size) == 0)
    return block;
#endif
  throw std::bad_alloc{};
}

void host_free(void* block) noexcept {
#if defined(_WIN32)
  _aligned_free(block);
#else
  std::free(block);
#endif
}
} // namespace

void* operator new(std::size_t size) {
  return host_allocate(size, __STDCPP_DEFAULT_NEW_ALIGNMENT__);
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void* operator new(std::size_t size, std::align_val_t align) {
  return host_allocate(size, static_cast<std::size_t>(align));
}
void* operator new[](std::size_t size, std::align_val_t align) {
  return ::operator new(size, align);
}

void operator delete(void* ptr) noexcept { host_free(ptr); }
void operator delete[](void* ptr) noexcept { host_free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { host_free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { host_free(ptr); }
void operator delete(void* ptr, std::align_val_t) noexcept { host_free(ptr); }
void operator delete[](void* ptr, std::align_val_t) noexcept { host_free(ptr); }
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept { host_free(ptr); }
void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept { host_free(ptr); }

int main(int argc, char** argv) {
  if (argc != 2)
    return 2;
  const std::string_view test{argv[1]};
  const bool control = test == "independent";
  if (!control && test != "route-heap" && test != "route-tag")
    return 2;
  const bool tag = test == "route-tag";
  mode = host_mode::independent;
  ::operator delete(::operator new(32));
  if (calls != 1 || max_depth != 1)
    return 4;
  calls = max_depth = 0;
  mode = control ? host_mode::independent : host_mode::route;
  bool rejected{};
  try {
    if (tag) {
      (void)caors::base::register_memory_tag("p01.long.tag.for.first.registration");
    } else {
      void* block = caors::base::allocate(32, 64);
      caors::base::deallocate(block);
    }
  } catch (const std::bad_alloc&) {
    rejected = true;
  }
  mode = host_mode::inactive;
  bool recovered = true;
  if (tag && rejected) {
    auto id = caors::base::register_memory_tag("p01.long.tag.for.first.registration");
    recovered = id.value() == 1 &&
                caors::base::register_memory_tag("p01.long.tag.for.first.registration") == id;
  }
  std::printf("%s calls=%u depth=%u rejected=%d recovered=%d\n", argv[1], calls, max_depth,
              rejected, recovered);
  if (!P01_EXPECT_INTERCEPT)
    return !rejected && calls == 0 && max_depth == 0 ? 0 : 1;
  if (control)
    return !rejected && calls > 0 && max_depth == 1 ? 0 : 1;
  return rejected && max_depth == 2 && depth == 0 && recovered ? 0 : 1;
}

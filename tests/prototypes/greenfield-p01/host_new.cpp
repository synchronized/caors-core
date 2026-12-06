// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include <cstdlib>
#include <new>

namespace {
thread_local bool in_new{};
thread_local unsigned new_calls{};

void* host_new(std::size_t size, std::size_t alignment) {
  // 任何递归都使本进程失败；普通委托从程序启动一直生效到退出。
  if (in_new)
    std::_Exit(90);
  struct active_call {
    active_call() { in_new = true; }
    ~active_call() { in_new = false; }
  };
  ++new_calls;
  for (;;) {
    try {
      active_call active;
      return caors::base::allocate(size, alignment);
    } catch (const std::bad_alloc&) {
      const auto handler = std::get_new_handler();
      if (!handler)
        throw;
      handler();
    }
  }
}

} // namespace

namespace p01 {
unsigned host_calls() noexcept { return new_calls; }
} // namespace p01

void* operator new(std::size_t n) { return host_new(n, __STDCPP_DEFAULT_NEW_ALIGNMENT__); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void* operator new(std::size_t n, std::align_val_t a) {
  return host_new(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
  try {
    return ::operator new(n);
  } catch (...) {
    return nullptr;
  }
}
void* operator new[](std::size_t n, const std::nothrow_t& tag) noexcept {
  return ::operator new(n, tag);
}
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
  try {
    return ::operator new(n, a);
  } catch (...) {
    return nullptr;
  }
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t& tag) noexcept {
  return ::operator new(n, a, tag);
}
void operator delete(void* p) noexcept { caors::base::deallocate(p); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }

void operator delete(void* p, const std::nothrow_t&) noexcept { ::operator delete(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { ::operator delete(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept {
  ::operator delete(p);
}
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept {
  ::operator delete(p);
}

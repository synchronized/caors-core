// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/memory/heap.h"

#include <cstdint>
#include <cstdlib>
#include <new>

namespace {
thread_local bool in_allocation = false;
thread_local unsigned host_calls = 0;

void* host_allocate(std::size_t size, std::size_t alignment) {
  // 同线程再次进入表示底层分配绕回宿主。立即结束，避免递归耗尽栈。
  if (in_allocation)
    std::_Exit(90);
  ++host_calls;
  struct active_call {
    active_call() { in_allocation = true; }
    ~active_call() { in_allocation = false; }
  };
#if CAORS_HAS_EXCEPTIONS
  for (;;) {
    try {
      active_call active;
      return caors::memory::heap_allocate(size, alignment);
    } catch (const std::bad_alloc&) {
      const auto handler = std::get_new_handler();
      if (!handler)
        throw;
      handler();
    }
  }
#else
  active_call active;
  return caors::memory::heap_allocate(size, alignment);
#endif
}
} // namespace

void* operator new(std::size_t size) {
  return host_allocate(size, caors::config::default_new_alignment);
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void* operator new(std::size_t size, std::align_val_t alignment) {
  return host_allocate(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
  return ::operator new(size, alignment);
}
void operator delete(void* ptr) noexcept { caors::memory::heap_deallocate(ptr); }
void operator delete[](void* ptr) noexcept { ::operator delete(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { ::operator delete(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { ::operator delete(ptr); }
void operator delete(void* ptr, std::align_val_t) noexcept { ::operator delete(ptr); }
void operator delete[](void* ptr, std::align_val_t) noexcept { ::operator delete(ptr); }
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept { ::operator delete(ptr); }
void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept {
  ::operator delete(ptr);
}

int main() {
  using namespace caors::memory;
  const auto before = statistics({});
  const auto initial_calls = host_calls;
  auto* block = ::operator new(97, std::align_val_t{4096});
  if (reinterpret_cast<std::uintptr_t>(block) % 4096 != 0 ||
      statistics({}).live_bytes != before.live_bytes + 97 || host_calls != initial_calls + 1)
    return 1;
  ::operator delete(block, std::align_val_t{4096});
  const auto tag = register_memory_tag("game.streaming.host.first.long.memory.tag");
  block = heap_allocate(0, 64, tag);
  heap_deallocate(block);
  const auto named = statistics(tag);
  return host_calls == initial_calls + 1 && statistics({}).live_bytes == before.live_bytes &&
                 named.allocation_count == 1 && named.deallocation_count == 1
             ? 0
             : 2;
}

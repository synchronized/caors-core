// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/heap.h"

#include <array>
#include <barrier>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string_view>
#include <thread>

namespace {
thread_local bool in_new{};
thread_local unsigned new_calls{};
thread_local unsigned raw_calls{};
thread_local unsigned fail_at{};
thread_local bool measure{};
constexpr auto long_name = "p01.first.long.tag.registration.for.metadata.growth";

void* host_new(std::size_t size, std::size_t alignment) {
  // 任何递归都使本进程失败；普通委托从程序启动一直生效到退出。
  if (in_new)
    std::_Exit(90);
  struct active_call {
    active_call() { in_new = true; }
    ~active_call() { in_new = false; }
  } active;
  ++new_calls;
  for (;;) {
    try {
      return caors::base::allocate(size, alignment);
    } catch (const std::bad_alloc&) {
      const auto handler = std::get_new_handler();
      if (!handler)
        throw;
      handler();
    }
  }
}

struct lifetime_probe {
  void* before_main = ::operator new(13);
  ~lifetime_probe() {
    ::operator delete(before_main);
    const auto tag = caors::base::register_memory_tag("p01.exit");
    void* p = caors::base::allocate(27, 32, tag);
    caors::base::deallocate(p);
  }
} lifetime;

bool check_pairing() {
  using namespace caors::base;
  const auto before = statistics({});
  const auto calls = new_calls;
  for (const std::size_t size : {0, 1, 97}) {
    for (const std::size_t alignment : {16, 64, 4096}) {
      auto* p = ::operator new[](size, std::align_val_t{alignment});
      if (!p || reinterpret_cast<std::uintptr_t>(p) % alignment != 0)
        return false;
      std::memset(p, 17, size);
      ::operator delete[](p, std::align_val_t{alignment});
    }
  }
  const auto after = statistics({});
  return new_calls == calls + 9 && before.live_bytes == after.live_bytes &&
         after.allocation_count == before.allocation_count + 9 &&
         after.deallocation_count == before.deallocation_count + 9;
}

bool check_heap_failure() {
  const auto original = caors::base::statistics({});
  void* p = nullptr;
  measure = true;
  fail_at = 1;
  try {
    p = ::operator new(16);
  } catch (const std::bad_alloc&) {
  }
  measure = false;
  if (p) {
    ::operator delete(p);
    return false;
  }
  const auto failed = caors::base::statistics({});
  return raw_calls == 1 && original.allocation_count == failed.allocation_count &&
         original.live_bytes == failed.live_bytes && check_pairing();
}

bool check_tags(unsigned n) {
  bool failed{};
  measure = true;
  fail_at = n;
  caors::base::memory_tag tag;
  try {
    tag = caors::base::register_memory_tag(long_name);
  } catch (const std::bad_alloc&) {
    failed = true;
  }
  measure = false;
  std::printf("raw_calls=%u\n", raw_calls);
  if (n == 0)
    return !failed && raw_calls && tag.value() == 1;
  if (!failed || raw_calls != n)
    return false;
  // 先分配给另一个名字，区分正确回滚与泄漏了半发布条目。
  if (caors::base::register_memory_tag("other").value() != 1)
    return false;
  tag = caors::base::register_memory_tag(long_name);
  if (tag.value() != 2 || caors::base::register_memory_tag(long_name) != tag)
    return false;
  void* p = caors::base::allocate(33, 64, tag);
  caors::base::deallocate(p);
  auto stats = caors::base::statistics(tag);
  return stats.live_bytes == 0 && stats.allocation_count == 1 && stats.deallocation_count == 1;
}

bool check_concurrent() {
  using namespace caors::base;
  constexpr std::size_t count = 8;
  std::barrier start{static_cast<std::ptrdiff_t>(count)};
  std::array<std::thread, count> threads;
  std::array<memory_tag, count> ids;
  std::array<void*, count> blocks{};
  for (std::size_t i = 0; i < count; ++i) {
    threads[i] = std::thread([&, i] {
      start.arrive_and_wait();
      ids[i] = register_memory_tag(long_name);
      blocks[i] = allocate(19, 64, ids[i]);
      start.arrive_and_wait();
      deallocate(blocks[(i + 1) % count]);
    });
  }
  for (auto& thread : threads)
    thread.join();
  for (auto id : ids)
    if (id.value() != 1)
      return false;
  const auto stats = statistics(ids[0]);
  return stats.live_bytes == 0 && stats.allocation_count == count &&
         stats.deallocation_count == count;
}
} // namespace

namespace p01 {
bool fail_raw_allocation() noexcept { return measure && ++raw_calls == fail_at; }
} // namespace p01

void* operator new(std::size_t n) { return host_new(n, __STDCPP_DEFAULT_NEW_ALIGNMENT__); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void* operator new(std::size_t n, std::align_val_t a) {
  return host_new(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
void operator delete(void* p) noexcept { caors::base::deallocate(p); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }

int main(int argc, char** argv) {
  if (argc < 2)
    return 2;
  const std::string_view mode{argv[1]};
  if (mode == "pairing")
    return check_pairing() ? 0 : 1;
  if (mode == "oom")
    return check_heap_failure() ? 0 : 1;
  if (mode == "concurrent")
    return check_concurrent() ? 0 : 1;
  if (mode == "tag" && argc == 3)
    return check_tags(static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10))) ? 0 : 1;
  return 2;
}

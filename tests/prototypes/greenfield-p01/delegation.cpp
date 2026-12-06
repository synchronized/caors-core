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

namespace p01 {
unsigned host_calls() noexcept;
}

namespace {
thread_local unsigned raw_calls{};
thread_local unsigned fail_at{};
thread_local bool measure{};
constexpr auto long_name = "p01.first.long.tag.registration.for.metadata.growth";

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
  const auto calls = p01::host_calls();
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
  return p01::host_calls() == calls + 9 && before.live_bytes == after.live_bytes &&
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

unsigned handler_calls{};
void recover() {
  ++handler_calls;
  ::operator delete(::operator new(8));
}

bool check_host_oom_policy() {
  const auto previous = std::set_new_handler(nullptr);
  measure = true;
  fail_at = 1;
  auto* missing = ::operator new[](32, std::align_val_t{128}, std::nothrow);
  measure = false;
  if (missing || raw_calls != 1)
    return false;

  std::set_new_handler(recover);
  raw_calls = 0;
  measure = true;
  auto* block = ::operator new(32, std::align_val_t{128}, std::nothrow);
  measure = false;
  std::set_new_handler(previous);
  const bool ok = block && reinterpret_cast<std::uintptr_t>(block) % 128 == 0 &&
                  handler_calls == 1 && raw_calls == 3;
  ::operator delete(block, std::align_val_t{128}, std::nothrow);
  return ok;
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

bool check_tag_limit() {
  using namespace caors::base;
  // 退出探针也会登记这个名字，预留一个真实编号。
  if (register_memory_tag("p01.exit").value() != 1 || register_memory_tag("second").value() != 2)
    return false;
  const auto last = register_memory_tag("last");
  measure = true;
  bool exhausted = false;
  try {
    (void)register_memory_tag("overflow");
  } catch (const std::bad_alloc&) {
    exhausted = true;
  }
  const auto existing = register_memory_tag("last");
  measure = false;
  void* block = allocate(9, 16, existing);
  deallocate(block);
  return exhausted && last.value() == CAORS_P01_TAG_LIMIT && existing == last && raw_calls == 0 &&
         statistics(existing).deallocation_count == 1;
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

int main(int argc, char** argv) {
  if (argc < 2)
    return 2;
  const std::string_view mode{argv[1]};
  if (mode == "pairing")
    return check_pairing() ? 0 : 1;
  if (mode == "host-oom")
    return check_host_oom_policy() ? 0 : 1;
  if (mode == "oom")
    return check_heap_failure() ? 0 : 1;
  if (mode == "tag-limit")
    return check_tag_limit() ? 0 : 1;
  if (mode == "concurrent")
    return check_concurrent() ? 0 : 1;
  if (mode == "tag" && argc == 3)
    return check_tags(static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10))) ? 0 : 1;
  return 2;
}

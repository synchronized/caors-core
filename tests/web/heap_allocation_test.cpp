// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/identity/string_name.h"
#include "caors/memory/heap.h"

#include <cerrno>
#include <new>

namespace {
unsigned fail_at = 0;
unsigned attempts = 0;
} // namespace

extern "C" int __real_posix_memalign(void**, std::size_t, std::size_t);
extern "C" int __wrap_posix_memalign(void** out, std::size_t alignment, std::size_t size) {
  if (fail_at && ++attempts == fail_at)
    return ENOMEM;
  return __real_posix_memalign(out, alignment, size);
}

int main() {
  using namespace caors::memory;
#if CAORS_HAS_EXCEPTIONS
  const auto before = statistics({});
  fail_at = 1;
  try {
    (void)heap_allocate(64, 64);
    return 1;
  } catch (const std::bad_alloc&) {
    fail_at = 0;
  }
  if (statistics({}).allocation_count != before.allocation_count)
    return 2;
  heap_deallocate(heap_allocate(64, 64));

  // 表初始化后只让新名称的分配失败，核对错误分类并验证可以重试。
  constexpr auto new_name = "game.streaming.name.for.native.allocation.failure";
  (void)caors::string_name::statistics();
  attempts = 0;
  fail_at = 1;
  const auto denied = caors::string_name::try_intern(new_name);
  fail_at = 0;
  if (denied || denied.error().code() != std::make_error_code(std::errc::not_enough_memory) ||
      caors::string_name::find(new_name) || !caors::string_name::try_intern(new_name))
    return 6;

  // 依次令每个底层申请失败，直至故障位置越过最后一次申请。
  const auto initial = memory_tag_table_statistics();
  constexpr auto name = "game.streaming.long.tag.for.native.allocation.failure";
  for (unsigned step = 1;; ++step) {
    attempts = 0;
    fail_at = step;
    const auto tag = try_register_memory_tag(name);
    fail_at = 0;
    const auto usage = memory_tag_table_statistics();
    if (tag) {
      attempts = 0;
      fail_at = 1;
      const auto label = memory_tag_name(*tag);
      fail_at = 0;
      if (attempts != 0 || label != name)
        return 5;
      return step > 1 && usage.entries == initial.entries + 1 && register_memory_tag(name) == *tag
                 ? 0
                 : 3;
    }
    if (attempts < step || tag.error() != std::errc::not_enough_memory ||
        usage.entries != initial.entries || usage.longest_name_bytes != initial.longest_name_bytes)
      return 4;
  }
#else
  heap_deallocate(heap_allocate(64, 64));
#endif
}

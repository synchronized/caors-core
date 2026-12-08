// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/async/task.h"

#include "caors/base/assert.h"

#include <limits>
#include <new>

namespace caors::async::detail {

namespace {
struct frame_header {
  memory::memory_resource* owner;
  std::size_t total;
};

std::size_t prefix_size(std::size_t alignment) noexcept {
  return (sizeof(frame_header) + alignment - 1) & ~(alignment - 1);
}
} // namespace

void* allocate_frame(std::size_t bytes, std::size_t alignment, memory::memory_resource& resource) {
  const auto prefix = prefix_size(alignment);
  if (bytes > (std::numeric_limits<std::size_t>::max)() - prefix) {
#if CAORS_HAS_EXCEPTIONS
    throw std::bad_alloc{};
#else
    CAORS_FATAL("协程帧大小溢出");
#endif
  }
  const auto total = bytes + prefix;
  auto* block = static_cast<std::byte*>(resource.allocate(total, alignment));
  ::new (block) frame_header{&resource, total};
  return block + prefix;
}

void deallocate_frame(void* ptr, std::size_t alignment) noexcept {
  // 参数构造抛出时也从原块取回大小，避免依赖编译器在异常路径上传入的帧大小。
  auto* block = static_cast<std::byte*>(ptr) - prefix_size(alignment);
  auto header = *std::launder(reinterpret_cast<frame_header*>(block));
  header.owner->deallocate(block, header.total, alignment);
}

} // namespace caors::async::detail

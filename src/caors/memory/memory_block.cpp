// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_block.h"

#include "detail/internal.h"

#include <utility>

namespace caors::memory {

memory_block::~memory_block() { reset(); }

memory_block::memory_block(memory_block&& other) noexcept : allocation_(other.release()) {}

memory_block& memory_block::operator=(memory_block&& other) noexcept {
  if (this != &other) {
    reset();
    allocation_ = other.release();
  }
  return *this;
}

released_block memory_block::release() noexcept {
  return std::exchange(allocation_, released_block{});
}

void memory_block::reset() noexcept {
  const auto old = release();
  if (old.data)
    old.resource->deallocate(old.data, old.size, old.alignment);
}

memory_block try_allocate_block(std::size_t size, std::size_t alignment,
                                memory_resource* resource) noexcept {
  if (!detail::is_power_of_two(alignment)) {
    return {};
  }

  memory_resource& resolved = detail::resolve_resource(resource);
  void* ptr = detail::try_resource_allocate(resolved, size, alignment);
  return ptr != nullptr ? memory_block{ptr, size, alignment, &resolved} : memory_block{};
}

memory_block allocate_block(std::size_t size, std::size_t alignment, memory_resource* resource) {
  detail::validate_alignment_or_fail(alignment);

  memory_resource& resolved = detail::resolve_resource(resource);
  void* ptr = resolved.allocate(size, alignment);
  return memory_block{ptr, size, alignment, &resolved};
}

} // namespace caors::memory

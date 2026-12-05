// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/memory_block.h"

#include "../memory/detail/internal.h"

namespace caors::core {

memory_block::~memory_block() { reset(); }

memory_block::memory_block(memory_block&& other) noexcept
    : ptr_(other.ptr_), size_(other.size_), alignment_(other.alignment_),
      resource_(other.resource_) {
  other.ptr_ = nullptr;
  other.size_ = 0;
  other.alignment_ = alignof(std::max_align_t);
  other.resource_ = nullptr;
}

memory_block& memory_block::operator=(memory_block&& other) noexcept {
  if (this != &other) {
    reset();
    ptr_ = other.ptr_;
    size_ = other.size_;
    alignment_ = other.alignment_;
    resource_ = other.resource_;
    other.ptr_ = nullptr;
    other.size_ = 0;
    other.alignment_ = alignof(std::max_align_t);
    other.resource_ = nullptr;
  }

  return *this;
}

void* memory_block::release() noexcept {
  void* ptr = ptr_;
  ptr_ = nullptr;
  return ptr;
}

void memory_block::reset() noexcept {
  if (ptr_ != nullptr && resource_ != nullptr) {
    resource_->deallocate(ptr_, size_, alignment_);
  }

  ptr_ = nullptr;
  size_ = 0;
  alignment_ = alignof(std::max_align_t);
  resource_ = nullptr;
}

memory_block try_allocate_block(std::size_t size, std::size_t alignment,
                                memory_resource* resource) noexcept {
  if (!memory::detail::is_power_of_two(alignment)) {
    return {};
  }

  memory_resource& resolved = memory::detail::resolve_resource(resource);
  void* ptr = memory::detail::try_resource_allocate(resolved, size, alignment);
  return ptr != nullptr ? memory_block{ptr, size, alignment, &resolved} : memory_block{};
}

memory_block allocate_block(std::size_t size, std::size_t alignment, memory_resource* resource) {
  memory::detail::validate_alignment_or_fail(alignment);

  memory_resource& resolved = memory::detail::resolve_resource(resource);
  void* ptr = resolved.allocate(size, alignment);
  return memory_block{ptr, size, alignment, &resolved};
}

} // namespace caors::core

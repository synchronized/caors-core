// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"

#include "caors/base/memory_resource.h"
#include "caors/config.h"
#include "detail/internal.h"

#include <new>

namespace caors::memory {

void* detail::try_resource_allocate(memory_resource& resource, std::size_t size,
                                    std::size_t alignment) noexcept {
#if CAORS_HAS_EXCEPTIONS
  try {
    return resource.allocate(size, alignment);
  } catch (...) {
    return nullptr;
  }
#else
  return resource.allocate(size, alignment);
#endif
}

callback_memory_resource::callback_memory_resource(allocate_fn allocate_fn,
                                                   deallocate_fn deallocate_fn, void* user_data)
    : allocate_fn_(allocate_fn), deallocate_fn_(deallocate_fn), user_data_(user_data) {
  if (allocate_fn_ == nullptr || deallocate_fn_ == nullptr) {
    detail::fail_invalid_argument("callback memory resource callbacks must not be null");
  }
}

callback_memory_resource::allocate_fn callback_memory_resource::allocate_callback() const noexcept {
  return allocate_fn_;
}

callback_memory_resource::deallocate_fn
callback_memory_resource::deallocate_callback() const noexcept {
  return deallocate_fn_;
}

void* callback_memory_resource::user_data() const noexcept { return user_data_; }

void* callback_memory_resource::do_allocate(std::size_t size, std::size_t alignment) {
  void* ptr = allocate_fn_(detail::normalize_size(size), alignment, user_data_);
  if (ptr == nullptr) {
    detail::fail_bad_alloc();
  }
  return ptr;
}

void callback_memory_resource::do_deallocate(void* ptr, std::size_t size,
                                             std::size_t alignment) noexcept {
  deallocate_fn_(ptr, detail::normalize_size(size), alignment, user_data_);
}

bool callback_memory_resource::do_is_equal(const memory_resource& other) const noexcept {
  const auto* rhs = dynamic_cast<const callback_memory_resource*>(&other);
  return rhs != nullptr && allocate_fn_ == rhs->allocate_fn_ &&
         deallocate_fn_ == rhs->deallocate_fn_ && user_data_ == rhs->user_data_;
}

memory_block::~memory_block() { reset(); }

memory_block::memory_block(memory_block&& other) noexcept
    : ptr_(other.ptr_), size_(other.size_), alignment_(other.alignment_),
      resource_(other.resource_) {
  other.ptr_ = nullptr;
  other.size_ = 0;
  other.alignment_ = default_memory_alignment;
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
    other.alignment_ = default_memory_alignment;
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
  alignment_ = default_memory_alignment;
  resource_ = nullptr;
}

memory_resource& get_system_memory_resource() noexcept { return base::default_resource(); }

memory_resource* get_default_memory_resource() noexcept {
  return &get_system_memory_resource();
}

memory_resource& process_resource() noexcept { return get_system_memory_resource(); }

memory_resource& library_resource() noexcept { return process_resource(); }

void* allocate(std::size_t size, std::size_t alignment, memory_resource* resource) {
  detail::validate_alignment_or_fail(alignment);
  return detail::resolve_resource(resource).allocate(size, alignment);
}

void deallocate(void* ptr, std::size_t size, std::size_t alignment,
                memory_resource* resource) noexcept {
  if (ptr != nullptr) {
    detail::resolve_resource(resource).deallocate(ptr, size, alignment);
  }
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

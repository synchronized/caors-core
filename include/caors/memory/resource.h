// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/allocator.h"
#include "caors/config.h"
#include "caors/base/export.h"

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace caors::memory {

inline constexpr std::size_t default_memory_alignment = alignof(std::max_align_t);

class CAORS_API callback_memory_resource final : public memory_resource {
public:
  using allocate_fn = void* (*)(std::size_t size, std::size_t alignment, void* user_data);
  using deallocate_fn = void (*)(void* ptr, std::size_t size, std::size_t alignment,
                                 void* user_data);

  callback_memory_resource(allocate_fn allocate, deallocate_fn deallocate,
                           void* user_data = nullptr);

  [[nodiscard]] allocate_fn allocate_callback() const noexcept;
  [[nodiscard]] deallocate_fn deallocate_callback() const noexcept;
  [[nodiscard]] void* user_data() const noexcept;

private:
  void* do_allocate(std::size_t size, std::size_t alignment) override;
  void do_deallocate(void* ptr, std::size_t size, std::size_t alignment) noexcept override;
  bool do_is_equal(const memory_resource& other) const noexcept override;

  allocate_fn allocate_fn_ = nullptr;
  deallocate_fn deallocate_fn_ = nullptr;
  void* user_data_ = nullptr;
};

namespace detail {
// 供明确返回空值的分配路径使用，调用方提供有效的 PMR 对齐。
[[nodiscard]] CAORS_API void* try_resource_allocate(memory_resource& resource, std::size_t size,
                                                    std::size_t alignment) noexcept;
} // namespace detail

[[nodiscard]] CAORS_API void* allocate(std::size_t size,
                                       std::size_t alignment = default_memory_alignment,
                                       memory_resource* resource = nullptr);
CAORS_API void deallocate(void* ptr, std::size_t size,
                          std::size_t alignment = default_memory_alignment,
                          memory_resource* resource = nullptr) noexcept;
using base::allocator;
using base::operator!=;
using base::operator==;

template <typename T, typename... Args>
[[nodiscard]] T* make(memory_resource* resource, Args&&... args) {
  memory_resource* resolved = resource != nullptr ? resource : &base::default_resource();
  void* storage = resolved->allocate(sizeof(T), alignof(T));

#if CAORS_HAS_EXCEPTIONS
  try {
    auto* value = static_cast<T*>(storage);
    allocator<T>{resolved}.construct(value, std::forward<Args>(args)...);
    return value;
  } catch (...) {
    resolved->deallocate(storage, sizeof(T), alignof(T));
    throw;
  }
#else
  auto* value = static_cast<T*>(storage);
  allocator<T>{resolved}.construct(value, std::forward<Args>(args)...);
  return value;
#endif
}

template <typename T> [[nodiscard]] T* make() {
  return make<T>(static_cast<memory_resource*>(nullptr));
}

template <typename T, typename First, typename... Rest>
  requires(!std::is_convertible_v<std::remove_cvref_t<First>, memory_resource*>)
[[nodiscard]] T* make(First&& first, Rest&&... rest) {
  return make<T>(static_cast<memory_resource*>(nullptr), std::forward<First>(first),
                 std::forward<Rest>(rest)...);
}

template <typename T> void destroy(T* ptr, memory_resource* resource = nullptr) noexcept {
  if (ptr == nullptr) {
    return;
  }

  memory_resource* resolved = resource != nullptr ? resource : &base::default_resource();
  ptr->~T();
  resolved->deallocate(ptr, sizeof(T), alignof(T));
}

} // namespace caors::memory

namespace caors {

using memory::deallocate;
using memory::default_memory_alignment;
using memory::destroy;
using memory::make;
using memory::operator!=;
using memory::operator==;
using memory::allocate;

} // namespace caors

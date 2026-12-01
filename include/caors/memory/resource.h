// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_MEMORY_RESOURCE_H_
#define CAORS_MEMORY_RESOURCE_H_

#include "caors/base/allocator.h"
#include "caors/config.h"
#include "caors/export.h"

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

/** @brief 拥有一块裸内存的 RAII 句柄。 */
class CAORS_API memory_block final {
public:
  constexpr memory_block() noexcept = default;
  ~memory_block();

  memory_block(const memory_block&) = delete;
  memory_block& operator=(const memory_block&) = delete;

  memory_block(memory_block&& other) noexcept;
  memory_block& operator=(memory_block&& other) noexcept;

  /** @brief 返回裸内存起始地址。 */
  [[nodiscard]] void* data() const noexcept { return ptr_; }
  /** @brief 返回分配时记录的大小。 */
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  /** @brief 返回分配时记录的对齐。 */
  [[nodiscard]] std::size_t alignment() const noexcept { return alignment_; }
  /** @brief 返回释放时使用的资源。 */
  [[nodiscard]] memory_resource* resource() const noexcept { return resource_; }
  /** @brief 判断当前是否拥有内存。 */
  [[nodiscard]] explicit operator bool() const noexcept { return ptr_ != nullptr; }

  /**
   * @brief 释放所有权并返回裸指针。
   *
   * 调用方接管释放责任，必须使用返回前记录的资源、大小和对齐释放该指针。
   */
  [[nodiscard]] void* release() noexcept;
  /** @brief 释放当前内存并清空句柄。 */
  void reset() noexcept;

private:
  friend CAORS_API memory_block try_allocate_block(std::size_t size, std::size_t alignment,
                                                   memory_resource* resource) noexcept;
  friend CAORS_API memory_block allocate_block(std::size_t size, std::size_t alignment,
                                               memory_resource* resource);

  constexpr memory_block(void* ptr, std::size_t size, std::size_t alignment,
                         memory_resource* resource) noexcept
      : ptr_(ptr), size_(size), alignment_(alignment), resource_(resource) {}

  void* ptr_ = nullptr;
  std::size_t size_ = 0;
  std::size_t alignment_ = default_memory_alignment;
  memory_resource* resource_ = nullptr;
};

[[nodiscard]] CAORS_API memory_resource& get_system_memory_resource() noexcept;
/** @brief 旧资源接口的固定默认值，与 get_system_memory_resource() 指向同一实例。 */
[[nodiscard]] CAORS_API memory_resource* get_default_memory_resource() noexcept;
/** @brief 旧资源接口中用于进程寿命数据的固定系统资源。 */
[[nodiscard]] CAORS_API memory_resource& process_resource() noexcept;
/**
 * @brief 兼容旧代码的库内部资源入口。
 *
 * 新代码应按生命周期选择 `process_resource()`、registry 注入资源、scratch 或 result resource。
 */
[[nodiscard]] CAORS_API memory_resource& library_resource() noexcept;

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
[[nodiscard]] CAORS_API memory_block
try_allocate_block(std::size_t size, std::size_t alignment = default_memory_alignment,
                   memory_resource* resource = nullptr) noexcept;
[[nodiscard]] CAORS_API memory_block
allocate_block(std::size_t size, std::size_t alignment = default_memory_alignment,
               memory_resource* resource = nullptr);

using base::allocator;
using base::operator!=;
using base::operator==;

template <typename T, typename... Args>
[[nodiscard]] T* make(memory_resource* resource, Args&&... args) {
  memory_resource* resolved = resource != nullptr ? resource : get_default_memory_resource();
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

  memory_resource* resolved = resource != nullptr ? resource : get_default_memory_resource();
  ptr->~T();
  resolved->deallocate(ptr, sizeof(T), alignof(T));
}

} // namespace caors::memory

namespace caors {

using memory::deallocate;
using memory::default_memory_alignment;
using memory::destroy;
using memory::get_default_memory_resource;
using memory::get_system_memory_resource;
using memory::library_resource;
using memory::make;
using memory::memory_block;
using memory::process_resource;
using memory::operator!=;
using memory::operator==;
using memory::allocate;
using memory::allocate_block;
using memory::try_allocate_block;

} // namespace caors

#endif

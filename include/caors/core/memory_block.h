// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/memory_resource.h"

#include <cstddef>

namespace caors::core {

/** @brief 独占一块裸内存的 RAII 句柄。借用的 PMR 资源须活过该分配。 */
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
  std::size_t alignment_ = alignof(std::max_align_t);
  memory_resource* resource_ = nullptr;
};

/** @brief 使用指定 PMR 分配裸存储，对齐无效或可恢复分配失败时返回空句柄。 */
[[nodiscard]] CAORS_API memory_block
try_allocate_block(std::size_t size, std::size_t alignment = alignof(std::max_align_t),
                   memory_resource* resource = nullptr) noexcept;
/** @brief 使用指定 PMR 分配裸存储，对齐须为非零二次幂；空资源指针选择固定默认资源。 */
[[nodiscard]] CAORS_API memory_block
allocate_block(std::size_t size, std::size_t alignment = alignof(std::max_align_t),
               memory_resource* resource = nullptr);

} // namespace caors::core

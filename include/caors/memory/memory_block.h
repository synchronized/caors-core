// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"

#include <cstddef>

namespace caors::memory {

/** @brief 手动接管的原始分配。data 非空时，接收方须按保存的参数归还一次。 */
struct released_block {
  void* data = nullptr;
  std::size_t size = 0;
  std::size_t alignment = alignof(std::max_align_t);
  memory_resource* resource = nullptr;
};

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
  [[nodiscard]] void* data() const noexcept { return allocation_.data; }
  /** @brief 返回分配时记录的大小。 */
  [[nodiscard]] std::size_t size() const noexcept { return allocation_.size; }
  /** @brief 返回分配时记录的对齐。 */
  [[nodiscard]] std::size_t alignment() const noexcept { return allocation_.alignment; }
  /** @brief 返回释放时使用的资源。 */
  [[nodiscard]] memory_resource* resource() const noexcept { return allocation_.resource; }
  /** @brief 判断当前是否拥有内存。 */
  [[nodiscard]] explicit operator bool() const noexcept { return allocation_.data != nullptr; }

  /** @brief 移交指针、大小、对齐和借用资源，使当前句柄恢复默认空状态。 */
  [[nodiscard]] released_block release() noexcept;
  /** @brief 释放当前内存并清空句柄。 */
  void reset() noexcept;

private:
  friend CAORS_API memory_block try_allocate_block(std::size_t size, std::size_t alignment,
                                                   memory_resource* resource) noexcept;
  friend CAORS_API memory_block allocate_block(std::size_t size, std::size_t alignment,
                                               memory_resource* resource);

  constexpr memory_block(void* ptr, std::size_t size, std::size_t alignment,
                         memory_resource* resource) noexcept
      : allocation_{ptr, size, alignment, resource} {}

  released_block allocation_{};
};

/** @brief 使用指定 PMR 分配裸存储，对齐无效或可恢复分配失败时返回空句柄。 */
[[nodiscard]] CAORS_API memory_block
try_allocate_block(std::size_t size, std::size_t alignment = alignof(std::max_align_t),
                   memory_resource* resource = nullptr) noexcept;
/** @brief 使用指定 PMR 分配裸存储，对齐须为非零二次幂；空资源指针选择固定默认资源。 */
[[nodiscard]] CAORS_API memory_block
allocate_block(std::size_t size, std::size_t alignment = alignof(std::max_align_t),
               memory_resource* resource = nullptr);

} // namespace caors::memory

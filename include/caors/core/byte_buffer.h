// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_BYTE_BUFFER_H_
#define CAORS_CORE_BYTE_BUFFER_H_

#include "caors/base/result.h"
#include "caors/memory/resource.h"

#include <algorithm>
#include <memory>
#include <span>
#include <utility>

namespace caors::core {

/** @brief 不可变的共享字节区间。切片独立持有底层分配，可跨线程只读。 */
class shared_byte_buffer final {
public:
  shared_byte_buffer() noexcept = default;
  /** @brief 将外部字节复制至长期堆，返回独立所有者。 */
  [[nodiscard]] static CAORS_API shared_byte_buffer copy(std::span<const std::byte> bytes);
  /** @brief 借用当前区间，拥有该区间的句柄须保持有效。 */
  [[nodiscard]] std::span<const std::byte> view() const noexcept {
    if (!bytes_)
      return {};
    return {bytes_.get(), size_};
  }
  /** @brief 共享给定子区间，越界返回 invalid_argument。 */
  [[nodiscard]] CAORS_API result<shared_byte_buffer> slice(std::size_t offset,
                                                           std::size_t size) const noexcept;

private:
  friend class byte_buffer;
  shared_byte_buffer(std::shared_ptr<const std::byte> bytes, std::size_t size) noexcept
      : bytes_(std::move(bytes)), size_(size) {}
  std::shared_ptr<const std::byte> bytes_;
  std::size_t size_ = 0;
};

/** @brief 使用借用资源的只移动字节缓冲。增长导致原视图失效。 */
class byte_buffer final {
public:
  explicit byte_buffer(memory_resource& resource = base::default_resource()) noexcept
      : resource_(&resource) {}
  byte_buffer(byte_buffer&& other) noexcept
      : block_(std::move(other.block_)), size_(std::exchange(other.size_, 0)),
        resource_(other.resource_) {}
  byte_buffer& operator=(byte_buffer&& other) noexcept {
    if (this != &other) {
      block_ = std::move(other.block_);
      size_ = std::exchange(other.size_, 0);
      resource_ = other.resource_;
    }
    return *this;
  }
  /** @brief 返回写入长度和已预留容量。 */
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return block_.size(); }
  [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
  [[nodiscard]] memory_resource& resource() const noexcept { return *resource_; }
  [[nodiscard]] std::byte* data() noexcept { return static_cast<std::byte*>(block_.data()); }
  [[nodiscard]] const std::byte* data() const noexcept {
    return static_cast<const std::byte*>(block_.data());
  }
  /** @brief 借用当前字节，读取前须完成未初始化区域的写入。 */
  [[nodiscard]] std::span<std::byte> view() noexcept { return {data(), size_}; }
  [[nodiscard]] std::span<const std::byte> view() const noexcept { return {data(), size_}; }
  auto begin() noexcept { return view().begin(); }
  auto end() noexcept { return view().end(); }
  auto begin() const noexcept { return view().begin(); }
  auto end() const noexcept { return view().end(); }
  std::byte& operator[](std::size_t index) noexcept { return view()[index]; }
  const std::byte& operator[](std::size_t index) const noexcept { return view()[index]; }
  /** @brief 预留至少指定容量，分配失败保留原值。 */
  CAORS_API void reserve(std::size_t capacity);
  /** @brief 调整长度，新增字节置零。 */
  CAORS_API void resize(std::size_t size);
  /** @brief 调整长度，调用者须在读取或发布前填充新增字节。 */
  CAORS_API void resize_uninitialized(std::size_t size);
  /** @brief 追加字节，允许来源为自身的已初始化子区间。 */
  CAORS_API void append(std::span<const std::byte> bytes);
  void push_back(std::byte byte) { append({&byte, 1}); }
  /** @brief 清空内容，保留容量及资源。 */
  void clear() noexcept { size_ = 0; }
  /** @brief
   * 消费长期堆缓冲；调用方保证字节已初始化且此后不再使用旧可写视图。其他资源返回错误并保留原值。 */
  [[nodiscard]] CAORS_API result<shared_byte_buffer> freeze() &&;
  friend bool operator==(const byte_buffer& a, const byte_buffer& b) noexcept {
    return std::ranges::equal(a.view(), b.view());
  }

private:
  memory::memory_block block_;
  std::size_t size_ = 0;
  memory_resource* resource_;
};

} // namespace caors::core

#endif

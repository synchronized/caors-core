// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/memory/default_resource.h"
#include "caors/memory/memory_block.h"
#include "caors/memory/memory_budget.h"

#include <algorithm>
#include <memory>
#include <span>
#include <utility>

namespace caors {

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
  friend class byte_writer;
  struct backing {
    // 逆序析构，先释放实际分配，再归还额度。
    memory_budget::reservation charge;
    memory_block block;

    backing() noexcept = default;
    backing(backing&&) noexcept = default;
    backing& operator=(backing&& other) noexcept {
      block = std::move(other.block);
      charge = std::move(other.charge);
      return *this;
    }
  };
  static shared_byte_buffer take_block(backing& storage, std::size_t size);
  shared_byte_buffer(std::shared_ptr<const std::byte> bytes, std::size_t size) noexcept
      : bytes_(std::move(bytes)), size_(size) {}
  std::shared_ptr<const std::byte> bytes_;
  std::size_t size_ = 0;
};

/** @brief 只移动字节缓冲。借用资源和可选预算须活过可变缓冲，增长导致原视图失效。 */
class byte_buffer final {
public:
  explicit byte_buffer(caors::memory_resource& resource = caors::default_resource()) noexcept
      : resource_(&resource) {}
  /** @brief 按分配容量占用预算。扩容时同时计入新旧块，额度不足按分配失败处理。 */
  explicit byte_buffer(memory_budget& budget,
                       memory_resource& resource = default_resource()) noexcept
      : resource_(&resource), budget_(&budget) {}
  byte_buffer(byte_buffer&& other) noexcept
      : backing_(std::move(other.backing_)), size_(std::exchange(other.size_, 0)),
        resource_(other.resource_), budget_(other.budget_),
        writable_alias_(std::exchange(other.writable_alias_, false)) {}
  byte_buffer& operator=(byte_buffer&& other) noexcept {
    if (this != &other) {
      backing_ = std::move(other.backing_);
      size_ = std::exchange(other.size_, 0);
      resource_ = other.resource_;
      budget_ = other.budget_;
      writable_alias_ = std::exchange(other.writable_alias_, false);
    }
    return *this;
  }
  /** @brief 返回写入长度和已预留容量。 */
  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return backing_.block.size(); }
  [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
  [[nodiscard]] caors::memory_resource& resource() const noexcept { return *resource_; }
  /** @brief 借出可写地址。若冻结时仍使用此块，冻结会复制已写入的字节。 */
  [[nodiscard]] std::byte* data() noexcept {
    writable_alias_ = static_cast<bool>(backing_.block);
    return storage();
  }
  [[nodiscard]] const std::byte* data() const noexcept {
    return static_cast<const std::byte*>(backing_.block.data());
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
  /** @brief 预留至少指定容量。额度不足抛出 std::bad_alloc，无异常构建终止。失败保留原值。 */
  CAORS_API void reserve(std::size_t capacity);
  /** @brief 尝试预留指定容量。超长、预算不足或可恢复的分配失败返回 false，原值不变。 */
  [[nodiscard]] CAORS_API bool try_reserve(std::size_t capacity) noexcept;
  /** @brief 调整长度，新增字节置零。 */
  CAORS_API void resize(std::size_t size);
  /** @brief 调整长度，调用者须在读取或发布前填充新增字节。 */
  CAORS_API void resize_uninitialized(std::size_t size);
  /** @brief 追加字节，允许来源为自身的已初始化子区间。 */
  CAORS_API void append(std::span<const std::byte> bytes);
  void push_back(std::byte byte) { append({&byte, 1}); }
  /** @brief 清空内容，保留容量及资源。 */
  void clear() noexcept { size_ = 0; }
  /** @brief 消费已初始化的长期堆缓冲，冻结后旧视图失效。
   * 当前块曾借出可写地址时复制其内容。复制额度不足返回 out_of_memory，临时资源返回
   * invalid_argument。失败保留原缓冲。冻结结果独立保有额度，可活过预算对象。
   */
  [[nodiscard]] CAORS_API result<shared_byte_buffer> freeze() &&;
  friend bool operator==(const byte_buffer& a, const byte_buffer& b) noexcept {
    return std::ranges::equal(a.view(), b.view());
  }

private:
  using backing = shared_byte_buffer::backing;
  [[nodiscard]] backing allocate(std::size_t capacity, memory_resource& resource) const;
  [[nodiscard]] bool grow(std::size_t capacity, std::span<const std::byte> suffix);
  [[nodiscard]] std::byte* storage() noexcept {
    return static_cast<std::byte*>(backing_.block.data());
  }
  backing backing_;
  std::size_t size_ = 0;
  caors::memory_resource* resource_;
  const memory_budget* budget_ = nullptr;
  bool writable_alias_ = false;
};

} // namespace caors

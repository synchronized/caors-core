// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_buffer.h"
#include "caors/base/assert.h"
#include "caors/base/allocator.h"

#include <cstring>
#include <limits>
#include <stdexcept>

namespace caors::core {
namespace {
constexpr std::size_t max_bytes =
    static_cast<std::size_t>((std::numeric_limits<std::ptrdiff_t>::max)());

[[noreturn]] void length_failure() {
#if CAORS_HAS_EXCEPTIONS
  throw std::length_error("byte_buffer");
#else
  CAORS_FATAL("byte_buffer capacity exceeded");
#endif
}

std::size_t growth(std::size_t current, std::size_t requested) {
  if (requested > max_bytes)
    length_failure();
  return std::max(requested, current > max_bytes / 2 ? max_bytes : current * 2);
}
} // namespace

void byte_buffer::reserve(std::size_t capacity) {
  if (capacity <= this->capacity())
    return;
  if (capacity > max_bytes)
    length_failure();
  auto replacement = allocate_block(capacity, alignof(std::byte), resource_);
  if (size_)
    std::memcpy(replacement.data(), data(), size_);
  block_ = std::move(replacement);
}

void byte_buffer::resize_uninitialized(std::size_t size) {
  if (size > capacity())
    reserve(growth(capacity(), size));
  size_ = size;
}

void byte_buffer::resize(std::size_t size) {
  const auto previous = size_;
  resize_uninitialized(size);
  if (size > previous)
    std::memset(data() + previous, 0, size - previous);
}

void byte_buffer::append(std::span<const std::byte> bytes) {
  if (bytes.empty())
    return;
  if (bytes.size() > max_bytes - size_)
    length_failure();
  const auto next = size_ + bytes.size();
  if (next <= capacity()) {
    std::memmove(data() + size_, bytes.data(), bytes.size());
  } else {
    // 输入可指向原块，完成两次复制后再释放原块。
    auto replacement =
        allocate_block(growth(capacity(), next), alignof(std::byte), resource_);
    auto* target = static_cast<std::byte*>(replacement.data());
    if (size_)
      std::memcpy(target, data(), size_);
    std::memcpy(target + size_, bytes.data(), bytes.size());
    block_ = std::move(replacement);
  }
  size_ = next;
}

result<shared_byte_buffer> byte_buffer::freeze() && {
  if (!size_) {
    block_.reset();
    return shared_byte_buffer{};
  }
  if (!(base::default_resource() == *resource_))
    return unexpected{error{errc::invalid_argument}};
  const auto* address = data();
  auto owner = std::allocate_shared<memory_block>(base::allocator<memory_block>{},
                                                          std::move(block_));
  return shared_byte_buffer{std::shared_ptr<const std::byte>{std::move(owner), address},
                            std::exchange(size_, 0)};
}

shared_byte_buffer shared_byte_buffer::copy(std::span<const std::byte> bytes) {
  byte_buffer owned;
  owned.append(bytes);
  return *std::move(owned).freeze();
}

result<shared_byte_buffer> shared_byte_buffer::slice(std::size_t offset,
                                                     std::size_t size) const noexcept {
  const auto bytes = view();
  if (offset > bytes.size() || size > bytes.size() - offset)
    return unexpected{error{errc::invalid_argument}};
  if (!size)
    return shared_byte_buffer{};
  return shared_byte_buffer{std::shared_ptr<const std::byte>{bytes_, bytes.data() + offset}, size};
}
} // namespace caors::core

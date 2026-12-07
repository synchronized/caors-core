// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_buffer.h"
#include "caors/base/assert.h"
#include "caors/memory/resource/allocator.h"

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
  auto replacement = memory::allocate_block(capacity, alignof(std::byte), resource_);
  if (size_)
    std::memcpy(replacement.data(), storage(), size_);
  block_ = std::move(replacement);
  writable_alias_ = false;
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
    std::memset(storage() + previous, 0, size - previous);
}

void byte_buffer::append(std::span<const std::byte> bytes) {
  if (bytes.empty())
    return;
  if (bytes.size() > max_bytes - size_)
    length_failure();
  const auto next = size_ + bytes.size();
  if (next <= capacity()) {
    std::memmove(storage() + size_, bytes.data(), bytes.size());
  } else {
    // 输入可指向原块，完成两次复制后再释放原块。
    auto replacement =
        memory::allocate_block(growth(capacity(), next), alignof(std::byte), resource_);
    auto* target = static_cast<std::byte*>(replacement.data());
    if (size_)
      std::memcpy(target, storage(), size_);
    std::memcpy(target + size_, bytes.data(), bytes.size());
    block_ = std::move(replacement);
    writable_alias_ = false;
  }
  size_ = next;
}

result<shared_byte_buffer> byte_buffer::freeze() && {
  if (!size_) {
    block_.reset();
    writable_alias_ = false;
    return shared_byte_buffer{};
  }
  if (!(memory::default_resource() == *resource_))
    return unexpected{error{errc::invalid_argument}};

  // 可互相释放的资源实例仍可能具有不同寿命。只有固定默认资源自身可随共享块转交。
  auto frozen = writable_alias_ || resource_ != &memory::default_resource()
                    ? shared_byte_buffer::copy(std::as_const(*this).view())
                    : shared_byte_buffer::take_block(block_, size_);
  block_.reset();
  size_ = 0;
  writable_alias_ = false;
  return frozen;
}

shared_byte_buffer shared_byte_buffer::take_block(memory::memory_block& block, std::size_t size) {
  if (!size)
    return {};
  const auto* address = static_cast<const std::byte*>(block.data());
  auto owner = std::allocate_shared<memory::memory_block>(memory::allocator<memory::memory_block>{},
                                                          std::move(block));
  return {std::shared_ptr<const std::byte>{std::move(owner), address}, size};
}

shared_byte_buffer shared_byte_buffer::copy(std::span<const std::byte> bytes) {
  if (bytes.empty())
    return {};
  auto block = memory::allocate_block(bytes.size(), alignof(std::byte));
  std::memcpy(block.data(), bytes.data(), bytes.size());
  return take_block(block, bytes.size());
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

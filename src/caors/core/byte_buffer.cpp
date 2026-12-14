// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_buffer.h"
#include "caors/base/assert.h"
#include "caors/base/config.h"
#include "caors/memory/allocator.h"

#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>

namespace caors {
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

[[noreturn]] void budget_failure() {
#if CAORS_HAS_EXCEPTIONS
  throw std::bad_alloc{};
#else
  CAORS_FATAL("byte_buffer budget exceeded");
#endif
}

std::size_t growth(std::size_t current, std::size_t requested) {
  if (requested > max_bytes)
    length_failure();
  return std::max(requested, current > max_bytes / 2 ? max_bytes : current * 2);
}
} // namespace

byte_buffer::backing byte_buffer::allocate(std::size_t capacity, memory_resource& resource) const {
  backing next;
  if (budget_) {
    next.charge = budget_->try_reserve(capacity);
    if (!next.charge)
      return {};
  }
  next.block = allocate_block(capacity, alignof(std::byte), &resource);
  return next;
}

bool byte_buffer::grow(std::size_t capacity, std::span<const std::byte> suffix) {
  auto replacement = allocate(capacity, *resource_);
  if (!replacement.block)
    return false;
  // 追加来源可以是旧块的子区间，完成两次复制后再归还原块和额度。
  auto* target = static_cast<std::byte*>(replacement.block.data());
  if (size_)
    std::memcpy(target, storage(), size_);
  if (!suffix.empty())
    std::memcpy(target + size_, suffix.data(), suffix.size());
  backing_ = std::move(replacement);
  writable_alias_ = false;
  return true;
}

void byte_buffer::reserve(std::size_t capacity) {
  if (capacity <= this->capacity())
    return;
  if (capacity > max_bytes)
    length_failure();
  if (!grow(capacity, {}))
    budget_failure();
}

bool byte_buffer::try_reserve(std::size_t capacity) noexcept {
  if (capacity <= this->capacity())
    return true;
  if (capacity > max_bytes)
    return false;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    return grow(capacity, {});
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    return false;
  }
#endif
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
  } else if (!grow(growth(capacity(), next), bytes))
    budget_failure();
  size_ = next;
}

result<shared_byte_buffer> byte_buffer::freeze() && {
  if (!size_) {
    backing_ = {};
    writable_alias_ = false;
    return shared_byte_buffer{};
  }
  if (!(caors::default_resource() == *resource_))
    return unexpected{error{errc::invalid_argument}};

  // 可互相释放的资源实例仍可能具有不同寿命。只有固定默认资源自身可随共享块转交。
  shared_byte_buffer frozen;
  if (writable_alias_ || resource_ != &caors::default_resource()) {
    auto copy = allocate(size_, default_resource());
    if (!copy.block)
      return unexpected{error{errc::out_of_memory}};
    std::memcpy(copy.block.data(), storage(), size_);
    frozen = shared_byte_buffer::take_block(copy, size_);
    backing_ = {};
  } else {
    frozen = shared_byte_buffer::take_block(backing_, size_);
  }
  size_ = 0;
  writable_alias_ = false;
  return frozen;
}

shared_byte_buffer shared_byte_buffer::take_block(backing& storage, std::size_t size) {
  const auto* address = static_cast<const std::byte*>(storage.block.data());
  if (!storage.charge) {
    auto owner =
        std::allocate_shared<memory_block>(allocator<memory_block>{}, std::move(storage.block));
    return {std::shared_ptr<const std::byte>{std::move(owner), address}, size};
  }
  auto owner = std::allocate_shared<backing>(allocator<backing>{}, std::move(storage));
  return {std::shared_ptr<const std::byte>{std::move(owner), address}, size};
}

shared_byte_buffer shared_byte_buffer::copy(std::span<const std::byte> bytes) {
  if (bytes.empty())
    return {};
  backing storage;
  storage.block = allocate_block(bytes.size(), alignof(std::byte));
  std::memcpy(storage.block.data(), bytes.data(), bytes.size());
  return take_block(storage, bytes.size());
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
} // namespace caors

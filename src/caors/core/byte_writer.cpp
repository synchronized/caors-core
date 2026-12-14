// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/byte_writer.h"
#include "caors/base/config.h"
#include "caors/memory/allocator.h"

#include <cstring>
#include <limits>
#include <new>

namespace caors {

result<byte_writer> byte_writer::create(std::size_t capacity,
                                        const memory_budget* budget) noexcept {
  if (capacity > static_cast<std::size_t>((std::numeric_limits<std::ptrdiff_t>::max)()))
    return unexpected{error{errc::invalid_argument}};

  backing storage;
  if (capacity) {
    if (budget) {
      storage.charge = budget->try_reserve(capacity);
      if (!storage.charge)
        return unexpected{error{errc::out_of_memory}};
    }
    storage.block = try_allocate_block(capacity, alignof(std::byte));
    if (!storage.block)
      return unexpected{error{errc::out_of_memory}};
    // 即使后端漏写了前缀中的部分字节，也不能暴露堆中残留的数据。
    std::memset(storage.block.data(), 0, capacity);
  }

  // 在借出可写地址前准备共享所有权，后端完成后只需转交别名。
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    return byte_writer{std::allocate_shared<backing>(allocator<backing>{}, std::move(storage))};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{error{errc::out_of_memory}};
  }
#endif
}

result<shared_byte_buffer> byte_writer::finish(result<std::size_t> completed) && noexcept {
  if (!owner_)
    return unexpected{error{errc::invalid_argument}};
  if (!completed && completed.error() == error{errc::pending})
    return unexpected{completed.error()};

  auto owner = std::move(owner_);
  if (!completed)
    return unexpected{completed.error().failed() ? completed.error()
                                                 : error{errc::invalid_argument}};
  if (*completed > owner->block.size())
    return unexpected{error{errc::invalid_argument}};
  if (*completed == 0)
    return shared_byte_buffer{};
  const auto* bytes = static_cast<const std::byte*>(owner->block.data());
  return shared_byte_buffer{std::shared_ptr<const std::byte>{std::move(owner), bytes}, *completed};
}

} // namespace caors

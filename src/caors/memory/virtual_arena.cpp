// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/virtual_arena.h"

#include "caors/platform/system_info.h"
#include "detail/internal.h"

#include <memory>
#include <utility>

namespace caors::memory {
result<void, std::error_code> virtual_arena::reserve(std::size_t bytes) noexcept {
  if (region_.size())
    return unexpected{std::make_error_code(std::errc::device_or_resource_busy)};
  auto region = platform::virtual_region::reserve(bytes);
  if (!region)
    return unexpected{region.error()};
  const auto page = platform::page_size();
  if (!page)
    return unexpected{page.error()};
  page_ = *page;
  region_ = std::move(*region);
  return {};
}

std::size_t virtual_arena::page_end(std::size_t offset) const noexcept {
  // offset 已通过容量校验，上取整不会超过整页的预留区末尾。
  const auto remainder = offset % page_;
  return remainder ? offset + (page_ - remainder) : offset;
}

result<void*, std::error_code> virtual_arena::try_allocate(std::size_t bytes,
                                                           std::size_t alignment) noexcept {
  if (!can_allocate())
    return unexpected{std::make_error_code(std::errc::operation_not_permitted)};
  if (!detail::is_power_of_two(alignment))
    return unexpected{std::make_error_code(std::errc::invalid_argument)};
  bytes = detail::normalize_size(bytes);
  auto available = region_.size() - used_;
  void* ptr = region_.data() + used_;
  if (!std::align(alignment, bytes, ptr, available))
    return unexpected{std::make_error_code(std::errc::not_enough_memory)};
  const auto end = region_.size() - available + bytes;
  if (end > committed_) {
    const auto next = page_end(end);
    const auto status = region_.commit(committed_, next - committed_);
    if (!status)
      return unexpected{status.error()};
    committed_ = next;
  }
  used_ = end;
  return ptr;
}

void* virtual_arena::do_allocate(std::size_t bytes, std::size_t alignment) {
  const auto allocated = try_allocate(bytes, alignment);
  if (!allocated)
    detail::fail_bad_alloc();
  return *allocated;
}

result<void, std::error_code> virtual_arena::reset() noexcept {
  if (!can_allocate())
    return unexpected{std::make_error_code(std::errc::operation_not_permitted)};
  used_ = 0;
  return {};
}

result<void, std::error_code> virtual_arena::trim() noexcept {
  if (!can_allocate())
    return unexpected{std::make_error_code(std::errc::operation_not_permitted)};
  const auto keep = page_end(used_);
  if (keep == committed_)
    return {};
  const auto status = region_.decommit(keep, committed_ - keep);
  if (status)
    committed_ = keep;
  return status;
}

result<void, std::error_code> virtual_arena::release() noexcept {
  auto status = region_.release();
  if (status)
    page_ = used_ = committed_ = 0;
  return status;
}
} // namespace caors::memory

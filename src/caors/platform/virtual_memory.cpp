// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/virtual_memory.h"

#include "detail/virtual_memory_native.h"

#include <cstdio>
#include <limits>
#include <utility>

namespace caors::platform {

virtual_region::virtual_region(virtual_region&& other) noexcept
    : base_(std::exchange(other.base_, nullptr)), size_(std::exchange(other.size_, 0)),
      page_(std::exchange(other.page_, 0)),
      release_only_(std::exchange(other.release_only_, false)) {}

virtual_region& virtual_region::operator=(virtual_region&& other) noexcept {
  if (this != &other) {
    cleanup();
    base_ = std::exchange(other.base_, nullptr);
    size_ = std::exchange(other.size_, 0);
    page_ = std::exchange(other.page_, 0);
    release_only_ = std::exchange(other.release_only_, false);
  }
  return *this;
}

virtual_region::~virtual_region() noexcept { cleanup(); }

void virtual_region::cleanup() noexcept {
  if (const auto status = release(); !status) {
    const auto error = status.error();
    std::fprintf(stderr, "CAORS virtual_region release failed: base=%p size=%zu error=%s:%d\n",
                 static_cast<void*>(base_), size_, error.category().name(), error.value());
  }
}

result<virtual_region, std::error_code> virtual_region::reserve(std::size_t bytes) noexcept {
  const auto page = detail::vm_page_size();
  if (!page)
    return unexpected{page.error()};
  if (bytes == 0)
    return unexpected{std::make_error_code(std::errc::invalid_argument)};
  const auto rem = bytes % *page;
  const auto extra = rem == 0 ? 0 : *page - rem;
  if (bytes > std::numeric_limits<std::size_t>::max() - extra)
    return unexpected{std::make_error_code(std::errc::value_too_large)};
  const auto size = bytes + extra;
  auto base = detail::vm_reserve(size);
  if (!base)
    return unexpected{base.error()};
  return virtual_region{*base, size, *page};
}

std::error_code virtual_region::check_range(std::size_t offset, std::size_t bytes) const noexcept {
  if (!can_modify())
    return std::make_error_code(std::errc::operation_not_permitted);
  if (!bytes || offset > size_ || bytes > size_ - offset || offset % page_ || bytes % page_)
    return std::make_error_code(std::errc::invalid_argument);
  return {};
}

result<void, std::error_code> virtual_region::commit(std::size_t offset,
                                                     std::size_t bytes) noexcept {
  if (const auto error = check_range(offset, bytes))
    return unexpected{error};
  if (const auto error = detail::vm_commit(base_ + offset, bytes)) {
    release_only_ = true;
    return unexpected{error};
  }
  return {};
}

result<void, std::error_code> virtual_region::decommit(std::size_t offset,
                                                       std::size_t bytes) noexcept {
  if (const auto error = check_range(offset, bytes))
    return unexpected{error};
  if (const auto error = detail::vm_decommit(base_ + offset, bytes)) {
    release_only_ = true;
    return unexpected{error};
  }
  return {};
}

result<void, std::error_code> virtual_region::release() noexcept {
  if (!size_)
    return {};
  if (const auto error = detail::vm_release(base_, size_)) {
    release_only_ = true;
    return unexpected{error};
  }
  base_ = nullptr;
  size_ = 0;
  page_ = 0;
  release_only_ = false;
  return {};
}
} // namespace caors::platform

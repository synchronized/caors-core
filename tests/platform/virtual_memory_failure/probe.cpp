// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/virtual_memory.h"
#include "detail/virtual_memory_native.h"

#include <array>
#include <cstdlib>
#include <utility>

namespace {
std::array<std::byte, 128> storage{};
unsigned releases{};
unsigned page_calls{};
bool deny_release{};

void check(bool condition) {
  if (!condition)
    std::abort();
}
} // namespace

namespace caors::platform::detail {
result<std::size_t, std::error_code> vm_page_size() noexcept { return std::size_t{64}; }
result<std::byte*, std::error_code> vm_reserve(std::size_t size) noexcept {
  check(size == storage.size());
  return storage.data();
}
std::error_code vm_commit(std::byte*, std::size_t) noexcept {
  ++page_calls;
  return std::make_error_code(std::errc::permission_denied);
}
std::error_code vm_decommit(std::byte*, std::size_t) noexcept {
  ++page_calls;
  return std::make_error_code(std::errc::resource_unavailable_try_again);
}
std::error_code vm_release(std::byte* base, std::size_t size) noexcept {
  check(base == storage.data() && size == storage.size());
  ++releases;
  return deny_release ? std::make_error_code(std::errc::device_or_resource_busy)
                      : std::error_code{};
}
} // namespace caors::platform::detail

int main() {
  using caors::platform::virtual_region;
  for (bool fail_commit : {true, false}) {
    auto region = virtual_region::reserve(128);
    check(region.has_value());
    const auto failure = fail_commit ? region->commit(64, 64) : region->decommit(64, 64);
    check(!failure && failure.error() == (fail_commit ? std::errc::permission_denied
                                                      : std::errc::resource_unavailable_try_again));
    auto moved = std::move(*region);
    check(!moved.can_modify() && !moved.commit(0, 64) && !moved.decommit(0, 64));
    check(moved.release().has_value());
  }
  check(page_calls == 2 && releases == 2);
  {
    auto region = virtual_region::reserve(128);
    check(region.has_value());
    deny_release = true;
    auto status = region->release();
    check(!status && status.error() == std::errc::device_or_resource_busy);
    check(region->data() == storage.data() && region->size() == 128 && !region->can_modify());
    deny_release = false;
    check(region->release().has_value() && region->release().has_value());
  }
  check(releases == 4);
  {
    auto region = virtual_region::reserve(128);
    check(region.has_value());
    deny_release = true;
  }
  check(releases == 5);
}

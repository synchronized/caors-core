// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"

#include <cstddef>
#include <system_error>

namespace caors::platform::detail {
result<std::size_t, std::error_code> vm_page_size() noexcept;
result<std::byte*, std::error_code> vm_reserve(std::size_t bytes) noexcept;
std::error_code vm_commit(std::byte* start, std::size_t bytes) noexcept;
std::error_code vm_decommit(std::byte* start, std::size_t bytes) noexcept;
std::error_code vm_release(std::byte* base, std::size_t size) noexcept;
} // namespace caors::platform::detail

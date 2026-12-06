// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/result.h"

#include <cstddef>
#include <span>
#include <system_error>

namespace caors::platform {

/** @brief 以系统熵填满缓冲，空缓冲直接成功。失败时整段内容均不可使用。
 * 可由多线程调用，各线程应提供独占的可写区间。
 */
[[nodiscard]] CAORS_API result<void, std::error_code>
secure_random(std::span<std::byte> output) noexcept;

} // namespace caors::platform

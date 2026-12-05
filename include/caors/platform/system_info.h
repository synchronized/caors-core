// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/result.h"

#include <cstddef>
#include <system_error>

namespace caors::platform {

/** @brief 系统页大小（字节），Web 返回线性内存页大小。成功值可跨线程复用。 */
[[nodiscard]] CAORS_API result<std::size_t, std::error_code> page_size() noexcept;

/** @brief 读取进程亲和性允许的逻辑处理器数量快照。无法确定时返回错误，单线程 Web 返回 1。 */
[[nodiscard]] CAORS_API result<unsigned, std::error_code> available_processor_count() noexcept;

} // namespace caors::platform

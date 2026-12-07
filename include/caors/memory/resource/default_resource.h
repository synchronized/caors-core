// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/memory_resource.h"

namespace caors::memory {

/** @brief 返回共享 Runtime 的固定默认 PMR 资源。支持并发分配，地址在 Runtime 存活期间稳定。 */
[[nodiscard]] CAORS_API memory_resource& default_resource() noexcept;

} // namespace caors::memory

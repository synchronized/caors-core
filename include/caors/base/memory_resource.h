// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_MEMORY_RESOURCE_H_
#define CAORS_BASE_MEMORY_RESOURCE_H_

#include "caors/export.h"

#include <memory_resource>

namespace caors::base {

/** @brief 返回共享 Runtime 的固定默认 PMR 资源。支持并发分配，地址在 Runtime 存活期间稳定。 */
[[nodiscard]] CAORS_API std::pmr::memory_resource& default_resource() noexcept;

} // namespace caors::base

#endif

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <memory_resource>

namespace caors::base::detail {
// 原始块和内部索引共用的进程寿命后端；不调用全局 new/delete。
std::pmr::memory_resource& heap_upstream() noexcept;
} // namespace caors::base::detail

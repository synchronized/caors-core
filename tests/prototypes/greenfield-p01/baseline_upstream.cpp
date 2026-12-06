// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/heap_upstream.h"

namespace caors::base::detail {
// 保留 v0.9.0 的标准 PMR 路径，供独立进程中的旧行为对照。
std::pmr::memory_resource& heap_upstream() noexcept { return *std::pmr::new_delete_resource(); }
} // namespace caors::base::detail

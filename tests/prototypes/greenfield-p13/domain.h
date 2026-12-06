// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include <cstdint>

namespace p13 {
// 零保留给空态；编号耗尽时拒绝新建。
std::uint64_t next_domain();
std::uint64_t plugin_domain();
} // namespace p13

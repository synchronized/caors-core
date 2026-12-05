// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

namespace caors::meta::cap {
/** @brief 绑定实例的编译期权限。只读视图仅可获取只读借用。 */
enum class access { read_only, read_write };
} // namespace caors::meta::cap

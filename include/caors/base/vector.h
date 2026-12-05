// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/allocator.h"

#include <vector>

namespace caors::base {

/** @brief 连续动态数组；默认分配器借用 Runtime 的固定 PMR。 */
template <typename T, typename Alloc = allocator<T>> using vector = std::vector<T, Alloc>;

} // namespace caors::base

namespace caors {
using base::vector;
} // namespace caors

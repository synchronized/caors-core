// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <vector>

namespace caors::containers {

/** @brief 连续动态数组；默认分配器借用 Runtime 的固定 PMR。 */
template <typename T, typename Alloc = caors::memory::allocator<T>>
using vector = std::vector<T, Alloc>;

} // namespace caors::containers

namespace caors {

/** @brief 动态数组的简写。 */
using containers::vector;

} // namespace caors

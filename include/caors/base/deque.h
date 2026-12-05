// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/allocator.h"

#include <deque>

namespace caors::base {

/** @brief 双端队列。 */
template <typename T, typename Alloc = allocator<T>> using deque = std::deque<T, Alloc>;

} // namespace caors::base

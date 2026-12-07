// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <deque>

namespace caors::containers {

/** @brief 双端队列。 */
template <typename T, typename Alloc = caors::memory::allocator<T>>
using deque = std::deque<T, Alloc>;

} // namespace caors::containers

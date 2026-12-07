// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <list>

namespace caors::containers {

/** @brief 双向链表。 */
template <typename T, typename Alloc = caors::memory::allocator<T>>
using list = std::list<T, Alloc>;

} // namespace caors::containers

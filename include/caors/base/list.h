// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/allocator.h"

#include <list>

namespace caors::base {

/** @brief 双向链表。 */
template <typename T, typename Alloc = allocator<T>> using list = std::list<T, Alloc>;

} // namespace caors::base

namespace caors {
using base::list;
} // namespace caors

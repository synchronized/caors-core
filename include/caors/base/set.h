// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/allocator.h"

#include <functional>
#include <set>

namespace caors::base {

/** @brief 按键排序的集合。 */
template <typename Key, typename Compare = std::less<Key>, typename Alloc = allocator<Key>>
using set = std::set<Key, Compare, Alloc>;

} // namespace caors::base

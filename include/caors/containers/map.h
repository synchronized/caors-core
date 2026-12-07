// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <functional>
#include <map>
#include <utility>

namespace caors::containers {

/** @brief 按键排序的映射。 */
template <typename Key, typename Value, typename Compare = std::less<Key>,
          typename Alloc = caors::memory::allocator<std::pair<const Key, Value>>>
using map = std::map<Key, Value, Compare, Alloc>;

} // namespace caors::containers

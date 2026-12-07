// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <functional>
#include <unordered_set>

namespace caors::containers {

/** @brief 基于标准哈希表的集合，支持透明查找策略。 */
template <typename Key, typename Hash = std::hash<Key>, typename Equal = std::equal_to<Key>,
          typename Alloc = caors::memory::allocator<Key>>
using unordered_set = std::unordered_set<Key, Hash, Equal, Alloc>;

} // namespace caors::containers

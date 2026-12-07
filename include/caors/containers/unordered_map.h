// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <functional>
#include <unordered_map>
#include <utility>

namespace caors::containers {

/** @brief 基于标准哈希表的映射，支持显式指定键策略与分配器。 */
template <typename Key, typename Value, typename Hash = std::hash<Key>,
          typename Equal = std::equal_to<Key>,
          typename Alloc = caors::memory::allocator<std::pair<const Key, Value>>>
using unordered_map = std::unordered_map<Key, Value, Hash, Equal, Alloc>;

} // namespace caors::containers

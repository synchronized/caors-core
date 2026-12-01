// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_CONTAINERS_H_
#define CAORS_BASE_CONTAINERS_H_

#include "caors/base/string.h"

#include <deque>
#include <functional>
#include <list>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace caors::base {

/** @brief 连续动态数组；默认分配器借用 Runtime 的固定 PMR。 */
template <typename T, typename Alloc = allocator<T>> using vector = std::vector<T, Alloc>;
/** @brief 双端队列。 */
template <typename T, typename Alloc = allocator<T>> using deque = std::deque<T, Alloc>;
/** @brief 双向链表。 */
template <typename T, typename Alloc = allocator<T>> using list = std::list<T, Alloc>;
/** @brief 按键排序的映射。 */
template <typename Key, typename Value, typename Compare = std::less<Key>,
          typename Alloc = allocator<std::pair<const Key, Value>>>
using map = std::map<Key, Value, Compare, Alloc>;
/** @brief 按键排序的集合。 */
template <typename Key, typename Compare = std::less<Key>, typename Alloc = allocator<Key>>
using set = std::set<Key, Compare, Alloc>;
/** @brief 基于标准哈希表的映射，支持显式指定键策略与分配器。 */
template <typename Key, typename Value, typename Hash = std::hash<Key>,
          typename Equal = std::equal_to<Key>,
          typename Alloc = allocator<std::pair<const Key, Value>>>
using unordered_map = std::unordered_map<Key, Value, Hash, Equal, Alloc>;
/** @brief 基于标准哈希表的集合，支持透明查找策略。 */
template <typename Key, typename Hash = std::hash<Key>, typename Equal = std::equal_to<Key>,
          typename Alloc = allocator<Key>>
using unordered_set = std::unordered_set<Key, Hash, Equal, Alloc>;

} // namespace caors::base

#endif

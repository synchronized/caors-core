// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_CONTAINERS_H_
#define CAORS_CORE_CONTAINERS_H_

#include "caors/base/containers.h"
#include "caors/core/small_vector.h"
#include "caors/memory/resource.h"

namespace caors::core {

using base::list;
using base::string;
using base::vector;

/** @brief 基于 Base 无序映射的哈希表别名。 */
template <typename K, typename V, typename Hash = std::hash<K>, typename Equal = std::equal_to<K>,
          typename Alloc = allocator<std::pair<const K, V>>>
using hash_map = base::unordered_map<K, V, Hash, Equal, Alloc>;

/** @brief 基于 Base 无序集合的哈希集合别名。 */
template <typename T, typename Hash = std::hash<T>, typename Equal = std::equal_to<T>,
          typename Alloc = allocator<T>>
using hash_set = base::unordered_set<T, Hash, Equal, Alloc>;

/** @brief 使用指定 CAORS 资源创建字符串。 */
[[nodiscard]] inline string make_string(memory_resource* resource = nullptr) {
  return string{allocator<char>{resource}};
}

/** @brief 使用指定 CAORS 资源创建动态数组。 */
template <typename T> [[nodiscard]] vector<T> make_vector(memory_resource* resource = nullptr) {
  return vector<T>{allocator<T>{resource}};
}

/** @brief 使用指定标准 PMR 创建内联动态数组，默认使用 Base 固定资源。 */
template <typename T, std::size_t InlineCapacity>
[[nodiscard]] small_vector<T, InlineCapacity>
make_small_vector(base::memory_resource& resource = base::default_resource()) {
  return small_vector<T, InlineCapacity>(resource);
}

/** @brief 使用指定 CAORS 资源创建双向链表。 */
template <typename T> [[nodiscard]] list<T> make_list(memory_resource* resource = nullptr) {
  return list<T>{allocator<T>{resource}};
}

/** @brief 使用指定 CAORS 资源创建哈希表。 */
template <typename K, typename V, typename Hash = std::hash<K>, typename Equal = std::equal_to<K>>
[[nodiscard]] hash_map<K, V, Hash, Equal> make_hash_map(memory_resource* resource = nullptr) {
  return hash_map<K, V, Hash, Equal>{
      typename hash_map<K, V, Hash, Equal>::allocator_type{resource}};
}

/** @brief 使用指定 CAORS 资源创建哈希集合。 */
template <typename T, typename Hash = std::hash<T>, typename Equal = std::equal_to<T>>
[[nodiscard]] hash_set<T, Hash, Equal> make_hash_set(memory_resource* resource = nullptr) {
  return hash_set<T, Hash, Equal>{typename hash_set<T, Hash, Equal>::allocator_type{resource}};
}

} // namespace caors::core

namespace caors {

using core::hash_map;
using core::hash_set;
using core::list;
using core::small_vector;
using core::string;
using core::vector;

using core::make_hash_map;
using core::make_hash_set;
using core::make_list;
using core::make_small_vector;
using core::make_string;
using core::make_vector;

} // namespace caors

#endif

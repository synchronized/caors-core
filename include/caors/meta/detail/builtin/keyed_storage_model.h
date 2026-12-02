// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_BUILTIN_KEYED_STORAGE_MODEL_H_
#define CAORS_META_DETAIL_BUILTIN_KEYED_STORAGE_MODEL_H_

#include "caors/meta/detail/keyed_storage.h"
#include "caors/meta/detail/value_ops_model.h"

#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace caors::meta::detail {

template <typename C> inline constexpr bool has_keyed_storage = false;
template <typename K, typename... Args>
inline constexpr bool has_keyed_storage<std::map<K, Args...>> = meta_copy_constructible<K>::value;
template <typename K, typename... Args>
inline constexpr bool has_keyed_storage<std::unordered_map<K, Args...>> =
    meta_copy_constructible<K>::value;
template <typename K, typename... Args>
inline constexpr bool has_keyed_storage<std::set<K, Args...>> = meta_copy_constructible<K>::value;
template <typename K, typename... Args>
inline constexpr bool has_keyed_storage<std::unordered_set<K, Args...>> =
    meta_copy_constructible<K>::value;

template <typename C> const keyed_storage& standard_keyed_storage() {
  using key = typename C::key_type;
  constexpr bool map = requires { typename C::mapped_type; };
  constexpr bool hashed = requires { typename C::hasher; };
  static const auto ops = [] {
    keyed_storage result{};
    result.first_duplicate = [](const void* host, std::span<void* const> keys,
                                memory_resource* resource) {
      const auto& source = *static_cast<const C*>(host);
      auto check = [&](auto& seen) {
        for (std::size_t i = 0; i < keys.size(); ++i)
          if (!seen.insert(static_cast<const key*>(keys[i])).second)
            return i;
        return keys.size();
      };
      // 比较借用的原生键，避免在暂存索引中再复制字符串等拥有型键。
      auto* scratch = resource ? resource : &base::default_resource();
      if constexpr (hashed) {
        auto hash = [h = source.hash_function()](const key* p) { return h(*p); };
        auto equal = [eq = source.key_eq()](const key* a, const key* b) { return eq(*a, *b); };
        std::pmr::unordered_set<const key*, decltype(hash), decltype(equal)> seen(0, hash, equal,
                                                                                  scratch);
        seen.reserve(keys.size());
        return check(seen);
      } else {
        auto less = [cmp = source.key_comp()](const key* a, const key* b) { return cmp(*a, *b); };
        std::pmr::set<const key*, decltype(less)> seen(less, scratch);
        return check(seen);
      }
    };
    constexpr bool installable = [] {
      if constexpr (map)
        return std::is_move_constructible_v<typename C::mapped_type> ||
               meta::detail::meta_copy_constructible<typename C::mapped_type>::value;
      else
        return true;
    }();
    if constexpr (meta::detail::meta_copy_constructible<key>::value && installable) {
      result.replace = [](void* host, std::span<void* const> keys, std::span<void* const> values) {
        auto& target = *static_cast<C*>(host);
        if (values.size() != (map ? keys.size() : 0))
          return false;
        auto staged = [&]() -> C {
          if constexpr (hashed)
            return C(0, target.hash_function(), target.key_eq(), target.get_allocator());
          else
            return C(target.key_comp(), target.get_allocator());
        }();
        if constexpr (hashed) {
          staged.max_load_factor(target.max_load_factor());
          staged.reserve(keys.size());
        }
        for (std::size_t i = 0; i < keys.size(); ++i) {
          const auto& k = *static_cast<const key*>(keys[i]);
          if constexpr (map) {
            using mapped = typename C::mapped_type;
            auto& v = *static_cast<mapped*>(values[i]);
            if constexpr (std::is_move_constructible_v<mapped>) {
              if (!staged.try_emplace(k, std::move(v)).second)
                return false;
            } else if (!staged.try_emplace(k, std::as_const(v)).second) {
              return false;
            }
          } else if (!staged.emplace(k).second) {
            return false;
          }
        }
        if constexpr (meta::detail::keyed_policy_supports<C, std::is_nothrow_swappable>()) {
          target.swap(staged);
        } else {
          // 无法无异常交换比较器时保留原策略对象，逐个转移同一分配器的节点。
          target.clear();
          while (!staged.empty())
            target.insert(staged.extract(staged.begin()));
        }
        return true;
      };
    }
    return result;
  }();
  return ops;
}

} // namespace caors::meta::detail

#endif

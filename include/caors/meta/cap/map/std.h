// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_MAP_STD_H_
#define CAORS_META_CAP_MAP_STD_H_

#include "caors/core/containers.h"
#include "caors/meta/cap/map/traits.h"

#include <map>
#include <memory>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace caors::meta::cap {
namespace detail {
template <typename C> struct standard_map_access {
  using key = typename C::key_type;
  static constexpr bool enabled = std::is_copy_constructible_v<key>;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static bool contains(const C& c, const key& k) { return c.contains(k); }
  static bool erase(C& c, const key& k) { return c.erase(k) != 0; }
  template <typename F> static bool visit(const C& c, F&& f) {
    for (const auto& entry : c)
      if (!f(entry.first, entry.second))
        return false;
    return true;
  }
  using mapped = typename C::mapped_type;
  static const mapped* find(const C& c, const key& k) {
    auto i = c.find(k);
    return i == c.end() ? nullptr : std::addressof(i->second);
  }
  static mapped* find_mutable(C& c, const key& k) {
    auto i = c.find(k);
    return i == c.end() ? nullptr : std::addressof(i->second);
  }
  static bool insert_unique(C& c, const key& k, mapped& v) {
    if constexpr (std::is_move_constructible_v<mapped>)
      return c.try_emplace(k, std::move(v)).second;
    else
      return c.try_emplace(k, std::as_const(v)).second;
  }
};
} // namespace detail
/** @brief `std::unordered_map` / `caors::hash_map` 的关联容器反射适配。 */
template <typename K, typename V, typename Hash, typename Equal, typename Allocator>
struct map_traits<std::unordered_map<K, V, Hash, Equal, Allocator>>
    : detail::standard_map_access<std::unordered_map<K, V, Hash, Equal, Allocator>> {
  using value_type = std::unordered_map<K, V, Hash, Equal, Allocator>;
  static constexpr bool is_associative = true;
  static constexpr bool standard_unique_keys = true;
  using key_type = std::remove_cv_t<K>;
  using mapped_type = std::remove_cv_t<V>;
  using map_type = std::unordered_map<K, V, Hash, Equal, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    if constexpr (std::is_same_v<Allocator, allocator<std::pair<const K, V>>>) {
      return "caors.hash_map";
    } else {
      return "std.unordered_map";
    }
  }

  [[nodiscard]] static std::size_t size(const map_type& values) noexcept { return values.size(); }

  static void clear(map_type& values) { values.clear(); }

  [[nodiscard]] static bool insert(map_type& values, key_type key, mapped_type value) {
    return values.emplace(std::move(key), std::move(value)).second;
  }
};

/** @brief `std::map` 的关联容器反射适配。 */
template <typename K, typename V, typename Compare, typename Allocator>
struct map_traits<std::map<K, V, Compare, Allocator>>
    : detail::standard_map_access<std::map<K, V, Compare, Allocator>> {
  using value_type = std::map<K, V, Compare, Allocator>;
  static constexpr bool is_associative = true;
  static constexpr bool standard_unique_keys = true;
  using key_type = std::remove_cv_t<K>;
  using mapped_type = std::remove_cv_t<V>;
  using map_type = std::map<K, V, Compare, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.map"; }

  [[nodiscard]] static std::size_t size(const map_type& values) noexcept { return values.size(); }

  static void clear(map_type& values) { values.clear(); }

  [[nodiscard]] static bool insert(map_type& values, key_type key, mapped_type value) {
    return values.emplace(std::move(key), std::move(value)).second;
  }
};

} // namespace caors::meta::cap

#endif

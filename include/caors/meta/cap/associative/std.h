// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_ASSOCIATIVE_STD_H_
#define CAORS_META_CAP_ASSOCIATIVE_STD_H_

#include "caors/core/containers.h"
#include "caors/meta/cap/associative/traits.h"
#include "caors/meta/cap/detail/keyed_bulk_model.h"

#include <map>
#include <memory>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace caors::meta::cap {
namespace detail {
template <typename C> struct standard_map_access {
  using key_type = typename C::key_type;
  static constexpr bool enabled = std::is_copy_constructible_v<key_type>;
  static constexpr bool owns_elements = true;
  static constexpr bool standard_unique_keys = true;
  static const keyed_bulk_ops* bulk_operations(std::type_identity<associative_traits<C>>) {
    return &standard_keyed_bulk_ops<C>();
  }
  static constexpr bool complete_coverage = true;
  using const_iterator = typename C::const_iterator;
  static const_iterator begin(const C& c) { return c.begin(); }
  static const_iterator end(const C& c) { return c.end(); }
  static const key_type* key(const const_iterator& i) { return std::addressof(i->first); }
  static const typename C::mapped_type* mapped(const const_iterator& i) {
    return std::addressof(i->second);
  }
  static bool contains(const C& c, const key_type& k) { return c.contains(k); }
  static bool erase(C& c, const key_type& k) { return c.erase(k) != 0; }
  template <typename F> static bool visit(const C& c, F&& f) {
    for (const auto& entry : c)
      if (!f(entry.first, entry.second))
        return false;
    return true;
  }
  using mapped_type = typename C::mapped_type;
  static const mapped_type* find(const C& c, const key_type& k) {
    auto i = c.find(k);
    return i == c.end() ? nullptr : std::addressof(i->second);
  }
  static mapped_type* find_mutable(C& c, const key_type& k)
    requires(!std::is_const_v<mapped_type>)
  {
    auto i = c.find(k);
    return i == c.end() ? nullptr : std::addressof(i->second);
  }
  static bool insert_unique(C& c, const key_type& k, mapped_type& v) {
    if constexpr (std::is_move_constructible_v<mapped_type>)
      return c.try_emplace(k, std::move(v)).second;
    else
      return c.try_emplace(k, std::as_const(v)).second;
  }
};
} // namespace detail
/** @brief `std::unordered_map` / `caors::hash_map` 的关联容器反射适配。 */
template <typename K, typename V, typename Hash, typename Equal, typename Allocator>
struct associative_traits<std::unordered_map<K, V, Hash, Equal, Allocator>>
    : detail::standard_map_access<std::unordered_map<K, V, Hash, Equal, Allocator>> {
  using value_type = std::unordered_map<K, V, Hash, Equal, Allocator>;
  static constexpr bool is_associative = true;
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
};

/** @brief `std::map` 的关联容器反射适配。 */
template <typename K, typename V, typename Compare, typename Allocator>
struct associative_traits<std::map<K, V, Compare, Allocator>>
    : detail::standard_map_access<std::map<K, V, Compare, Allocator>> {
  using value_type = std::map<K, V, Compare, Allocator>;
  static constexpr bool is_associative = true;
  using key_type = std::remove_cv_t<K>;
  using mapped_type = std::remove_cv_t<V>;
  using map_type = std::map<K, V, Compare, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.map"; }

  [[nodiscard]] static std::size_t size(const map_type& values) noexcept { return values.size(); }
};

} // namespace caors::meta::cap

#endif

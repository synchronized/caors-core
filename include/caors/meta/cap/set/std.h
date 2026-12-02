// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SET_STD_H_
#define CAORS_META_CAP_SET_STD_H_

#include "caors/core/containers.h"
#include "caors/meta/cap/detail/keyed_bulk_model.h"
#include "caors/meta/cap/set/traits.h"

#include <memory>
#include <set>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace caors::meta::cap {
namespace detail {
template <typename C> struct standard_set_access {
  using key = typename C::key_type;
  static constexpr bool enabled = std::is_copy_constructible_v<key>;
  static constexpr bool owns_elements = true;
  static constexpr bool standard_unique_keys = true;
  static const keyed_bulk_ops* bulk_operations(std::type_identity<set_traits<C>>) {
    return &standard_keyed_bulk_ops<C>();
  }
  static constexpr bool complete_coverage = true;
  using const_iterator = typename C::const_iterator;
  static const_iterator begin(const C& c) { return c.begin(); }
  static const_iterator end(const C& c) { return c.end(); }
  static const key* value(const const_iterator& i) { return std::addressof(*i); }
  static bool contains(const C& c, const key& k) { return c.contains(k); }
  static bool erase(C& c, const key& k) { return c.erase(k) != 0; }
  template <typename F> static bool visit(const C& c, F&& f) {
    for (const auto& entry : c)
      if (!f(entry))
        return false;
    return true;
  }
  static bool insert_unique(C& c, const key& k) { return c.emplace(k).second; }
};
} // namespace detail
/** @brief `std::unordered_set` / `caors::hash_set` 的集合容器反射适配。 */
template <typename T, typename Hash, typename Equal, typename Allocator>
struct set_traits<std::unordered_set<T, Hash, Equal, Allocator>>
    : detail::standard_set_access<std::unordered_set<T, Hash, Equal, Allocator>> {
  using value_type = std::unordered_set<T, Hash, Equal, Allocator>;
  static constexpr bool is_set = true;
  using element_type = std::remove_cv_t<T>;
  using key_type = element_type;
  using set_type = std::unordered_set<T, Hash, Equal, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    if constexpr (std::is_same_v<Allocator, allocator<T>>) {
      return "caors.hash_set";
    } else {
      return "std.unordered_set";
    }
  }

  [[nodiscard]] static std::size_t size(const set_type& values) noexcept { return values.size(); }
};

/** @brief `std::set` 的集合容器反射适配。 */
template <typename T, typename Compare, typename Allocator>
struct set_traits<std::set<T, Compare, Allocator>>
    : detail::standard_set_access<std::set<T, Compare, Allocator>> {
  using value_type = std::set<T, Compare, Allocator>;
  static constexpr bool is_set = true;
  using element_type = std::remove_cv_t<T>;
  using key_type = element_type;
  using set_type = std::set<T, Compare, Allocator>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.set"; }

  [[nodiscard]] static std::size_t size(const set_type& values) noexcept { return values.size(); }
};

} // namespace caors::meta::cap

#endif

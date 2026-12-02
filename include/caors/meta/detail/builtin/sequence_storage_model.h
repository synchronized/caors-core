// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/small_vector.h"
#include "caors/meta/cap/sequence/traits.h"
#include "caors/meta/cap/sequence_identity/identified_sequence.h"
#include "caors/meta/detail/sequence_storage.h"
#include "caors/meta/detail/value_ops_model.h"
#include <array>
#include <deque>
#include <forward_list>
#include <iterator>
#include <list>
#include <ranges>
#include <vector>

namespace caors::meta::detail {
template <typename C> struct native_sequence_access {};
// 区间构造按输入顺序接收候选。相同的 allocator 允许完整构造后一次交换。
template <typename Container> struct owning_std_sequence {
  template <typename Elements>
  static bool replace_elements(Container& dest, Elements sources)
    requires(std::is_move_constructible_v<typename Container::value_type> ||
             meta::detail::meta_copy_constructible<typename Container::value_type>::value)
  {
    if constexpr (std::is_move_constructible_v<typename Container::value_type>) {
      Container candidate(std::make_move_iterator(sources.begin()),
                          std::make_move_iterator(sources.end()), dest.get_allocator());
      dest.swap(candidate);
    } else {
      Container candidate(sources.begin(), sources.end(), dest.get_allocator());
      dest.swap(candidate);
    }
    return true;
  }
};

template <typename Container> struct linked_sequence : owning_std_sequence<Container> {
  template <typename Visit> static bool visit_elements(const Container& values, Visit visit) {
    for (const auto& value : values)
      if (!visit(value))
        return false;
    return true;
  }
};

template <typename Container, typename T, std::size_t N> struct fixed_sequence_edit {
private:
  using leaf_type = std::remove_all_extents_t<T>;

  // 原生数组没有整行赋值。沿静态维度安装已构造的候选，保留目标元素的生命周期和分配器。
  template <typename Element> static void install(Element& dest, Element& source) {
    if constexpr (std::is_bounded_array_v<Element>) {
      for (std::size_t i = 0; i < std::extent_v<Element>; ++i)
        install(dest[i], source[i]);
    } else if constexpr (meta::detail::meta_move_assignable<Element>()) {
      dest = std::move(source);
    } else {
      dest = std::as_const(source);
    }
  }

public:
  template <typename Elements>
  static bool replace_elements(Container& dest, Elements sources)
    requires(!std::is_const_v<leaf_type> && (meta::detail::meta_move_assignable<leaf_type>() ||
                                             meta::detail::meta_copy_assignable<leaf_type>::value))
  {
    if (sources.size() != N)
      return false;
    for (std::size_t i = 0; i < N; ++i)
      install(dest[i], sources[i]);
    return true;
  }
};
template <typename T, typename A>
struct native_sequence_access<std::vector<T, A>> : owning_std_sequence<std::vector<T, A>> {};
template <typename T, typename A>
struct native_sequence_access<std::deque<T, A>> : owning_std_sequence<std::deque<T, A>> {};
template <typename T, typename A>
struct native_sequence_access<std::list<T, A>> : linked_sequence<std::list<T, A>> {};
template <typename T, typename A>
struct native_sequence_access<std::forward_list<T, A>> : linked_sequence<std::forward_list<T, A>> {
};

template <typename T, std::size_t N>
struct native_sequence_access<std::array<T, N>> : fixed_sequence_edit<std::array<T, N>, T, N> {};
template <typename T, std::size_t N>
struct native_sequence_access<T[N]> : fixed_sequence_edit<T[N], T, N> {};
template <typename T, std::size_t N> struct native_sequence_access<base::small_vector<T, N>> {
  using value_type = base::small_vector<T, N>;
  template <typename Elements>
  static bool replace_elements(value_type& dest, Elements sources)
    requires(std::is_move_constructible_v<T> || meta::detail::meta_copy_constructible<T>::value)
  {
    value_type candidate(dest.get_allocator());
    candidate.reserve(sources.size());
    for (T& source : sources) {
      if constexpr (std::is_move_constructible_v<T>)
        candidate.emplace_back(std::move(source));
      else
        candidate.emplace_back(std::as_const(source));
    }
    dest = std::move(candidate);
    return true;
  }
};
template <typename T> struct native_sequence_access<core::identified_sequence<T>> {
  using container = core::identified_sequence<T>;
  static bool replace_identified(void* target, std::span<const base::guid> ids,
                                 std::span<void* const> elements)
    requires requires(container& c, T& value) {
      cap::sequence_identity_traits<container>::insert_identified(c, 0, base::guid{}, value);
    }
  {
    if (ids.size() != elements.size())
      return false;
    auto& dest = *static_cast<container*>(target);
    container staged(dest.get_allocator());
    for (std::size_t i = 0; i < ids.size(); ++i)
      if (!cap::sequence_identity_traits<container>::insert_identified(
              staged, i, ids[i], *static_cast<T*>(elements[i])))
        return false;
    dest = std::move(staged);
    return true;
  }
};

template <typename T> T& unpack_sequence_element(void* value) { return *static_cast<T*>(value); }

template <typename C>
bool replace_sequence_elements(void* target, std::span<void* const> values)
  requires requires(C& dest) {
    native_sequence_access<C>::replace_elements(
        dest,
        values | std::views::transform(
                     unpack_sequence_element<typename cap::sequence_traits<C>::element_type>));
  }
{
  using element = typename cap::sequence_traits<C>::element_type;
  return native_sequence_access<C>::replace_elements(
      *static_cast<C*>(target), values | std::views::transform(unpack_sequence_element<element>));
}

template <typename native> const sequence_storage* sequence_storage_of() {
  using Traits = native_sequence_access<native>;
  using element = typename cap::sequence_traits<native>::element_type;
  static const auto storage = [] {
    sequence_storage result{};
    if constexpr (requires { &Traits::replace_identified; })
      result.replace_identified = &Traits::replace_identified;
    if constexpr (requires(const native& c, bool (*visit)(const element&)) {
                    Traits::visit_elements(c, visit);
                  })
      result.walk = [](const void* p, void* context, sequence_storage::visitor visit) {
        return Traits::visit_elements(*static_cast<const native*>(p), [&](const element& e) {
          return visit(context, std::addressof(e));
        });
      };
    if constexpr (requires { &replace_sequence_elements<native>; })
      result.replace = &replace_sequence_elements<native>;
    return result;
  }();
  return &storage;
}

} // namespace caors::meta::detail

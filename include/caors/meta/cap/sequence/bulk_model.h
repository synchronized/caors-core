// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/small_vector.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/detail/type/native_ops_model.h"
#include <iterator>
#include <ranges>

namespace caors::meta::cap::detail {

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

template <typename Container, typename T, std::size_t N> struct fixed_sequence_replace {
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
  // 固定序列只需按下标读取。直接借用数组，避免旧版 STL 的 transform_view 推导出数组返回值。
  static bool replace_from_pointers(Container& dest, std::span<void* const> sources)
    requires(!std::is_const_v<leaf_type> && (meta::detail::meta_move_assignable<leaf_type>() ||
                                             meta::detail::meta_copy_assignable<leaf_type>::value))
  {
    if (sources.size() != N)
      return false;
    for (std::size_t i = 0; i < N; ++i)
      install(dest[i], *static_cast<T*>(sources[i]));
    return true;
  }
};
template <typename T, std::size_t N> struct small_vector_replace {
  using value_type = caors::small_vector<T, N>;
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
template <typename T> T& unpack_sequence_element(void* value) { return *static_cast<T*>(value); }

template <typename Traits> const sequence_bulk_ops* sequence_bulk_for() {
  using C = typename Traits::value_type;
  using Access = typename Traits::bulk_adapter;
  using element = typename Traits::element_type;
  static const auto storage = [] {
    sequence_bulk_ops result{};
    if constexpr (requires(const C& c, bool (*visit)(const element&)) {
                    Access::visit_elements(c, visit);
                  })
      result.walk = [](const void* p, void* context, sequence_bulk_ops::visitor visit) {
        return Access::visit_elements(*static_cast<const C*>(p), [&](const element& e) {
          return visit(context, std::addressof(e));
        });
      };
    if constexpr (requires(C& dest, std::span<void* const> values) {
                    Access::replace_from_pointers(dest, values);
                  }) {
      result.replace = [](void* p, std::span<void* const> values) {
        return Access::replace_from_pointers(*static_cast<C*>(p), values);
      };
    } else if constexpr (requires(C& dest, std::span<void* const> values) {
                           Access::replace_elements(
                               dest,
                               values | std::views::transform(unpack_sequence_element<element>));
                         })
      result.replace = [](void* p, std::span<void* const> values) {
        return Access::replace_elements(
            *static_cast<C*>(p), values | std::views::transform(unpack_sequence_element<element>));
      };
    return result;
  }();
  return &storage;
}
} // namespace caors::meta::cap::detail

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/core/erased_storage.h"
#include "caors/meta/cap/detail/keyed_ops.h"

#include <concepts>
#include <iterator>

namespace caors::meta::cap::detail {
template <typename Traits, bool Map, keyed_visit Visit> const keyed_iteration* iteration_for() {
  using C = typename Traits::value_type;
  if constexpr (requires(const C& c) {
                  Traits::begin(c);
                  { Traits::end(c) } -> std::same_as<decltype(Traits::begin(c))>;
                }) {
    using It = decltype(Traits::begin(std::declval<const C&>()));
    constexpr bool readable = [] {
      if constexpr (Map)
        return requires(const It& i) {
          { Traits::key(i) } -> std::convertible_to<const typename Traits::key_type*>;
          { Traits::mapped(i) } -> std::convertible_to<const typename Traits::mapped_type*>;
        };
      else
        return requires(const It& i) {
          { Traits::value(i) } -> std::convertible_to<const typename Traits::key_type*>;
        };
    }();
    if constexpr (std::forward_iterator<It> && readable) {
      static const keyed_iteration ops{Visit,
                                       [](caors::erased_storage& out, const void* p, bool end) {
                                         const auto& c = *static_cast<const C*>(p);
                                         out.emplace<It>(end ? Traits::end(c) : Traits::begin(c));
                                       },
                                       [](caors::erased_storage& out, const void* p) {
                                         out.emplace<It>(*static_cast<const It*>(p));
                                       },
                                       [](void* p) { ++*static_cast<It*>(p); },
                                       [](const void* a, const void* b) {
                                         return *static_cast<const It*>(a) ==
                                                *static_cast<const It*>(b);
                                       },
                                       [](const void* p) -> std::pair<const void*, const void*> {
                                         const auto& i = *static_cast<const It*>(p);
                                         if constexpr (Map)
                                           return {Traits::key(i), Traits::mapped(i)};
                                         else
                                           return {Traits::value(i), nullptr};
                                       }};
      return &ops;
    } else {
      return nullptr;
    }
  } else {
    return nullptr;
  }
}
} // namespace caors::meta::cap::detail

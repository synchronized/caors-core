// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/pair/traits.h"
#include "caors/meta/cap/tuple/contract.h"
#include "caors/meta/cap/tuple/traits.h"

#include <array>
#include <utility>

namespace caors::meta::cap {
namespace detail {
template <typename T> struct native_tuple_traits : tuple_traits<T> {
  using value_type = T;
};
/** @brief 既有 pair 适配按 first、second 顺序提供两个位置。 */
template <typename T>
  requires pair_traits<T>::is_pair
struct native_tuple_traits<T> {
  using value_type = T;
  using pair = pair_traits<T>;
  static constexpr bool is_tuple = true;
  static constexpr std::size_t size = 2;
  template <std::size_t I>
  using element_type =
      std::conditional_t<I == 0, typename pair::first_type, typename pair::second_type>;
  template <std::size_t I> static const element_type<I>* element(const T& host) noexcept {
    static_assert(I < size);
    if constexpr (I == 0)
      return pair::first(host);
    else
      return pair::second(host);
  }
  template <std::size_t I> static auto element(T& host) noexcept {
    static_assert(I < size);
    if constexpr (I == 0)
      return pair::first(host);
    else
      return pair::second(host);
  }
};

}
/** @brief 把各位置的强类型访问器装配成共享的静态操作表，无须为对象分配内存。 */
template <typename Traits>
  requires Traits::is_tuple
struct model<tuple, Traits> {
  using host = typename Traits::value_type;

  template <std::size_t I> static constexpr tuple_element_ops slot() {
    tuple_element_ops ops{};
    ops.type = &detail::related_type<typename Traits::template element_type<I>>;
    ops.element = [](const void* p) noexcept -> const void* {
      return Traits::template element<I>(*static_cast<const host*>(p));
    };
    if constexpr (requires(host& h) {
                    {
                      Traits::template element<I>(h)
                    }
                    -> detail::writable_element_pointer<typename Traits::template element_type<I>>;
                  })
      ops.mutable_element = [](void* p) noexcept -> void* {
        return Traits::template element<I>(*static_cast<host*>(p));
      };
    return ops;
  }
  static binding<tuple> make() {
    static constexpr auto slots = []<std::size_t... I>(std::index_sequence<I...>) {
      return std::array<tuple_element_ops, sizeof...(I)>{slot<I>()...};
    }(std::make_index_sequence<Traits::size>{});
    return {tuple_ops{slots}};
  }
};
} // namespace caors::meta::cap

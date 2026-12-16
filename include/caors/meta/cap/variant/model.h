// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/detail/related_type.h"
#include "caors/meta/cap/model.h"
#include "caors/meta/cap/variant/contract.h"
#include "caors/meta/detail/type/native_ops_model.h"
#include <array>

namespace caors::meta::cap {
/** @brief 以编译期下标装配每个分支，所有候选均可安装时才提供切换操作。 */
template <typename Traits>
  requires Traits::enabled && (Traits::size > 0)
struct model<variant, Traits> {
  using host = typename Traits::value_type;
  template <std::size_t I> using element = typename Traits::template alternative_type<I>;
  template <std::size_t I>
  static constexpr bool installable =
      (std::is_move_constructible_v<element<I>> ||
       meta::detail::meta_copy_constructible<element<I>>::value) &&
      requires(host& h, element<I>& e) { Traits::template install<I>(h, e); };
  template <std::size_t... I> static binding<variant> assemble(std::index_sequence<I...>) {
    static constexpr std::array types{&detail::related_type<element<I>>...};
    static constexpr std::array values{
        +[](const host& h) -> const void* { return Traits::template alternative<I>(h); }...};
    variant_ops ops{};
    ops.index = [](const void* p) -> std::optional<std::size_t> {
      auto i = Traits::index(*static_cast<const host*>(p));
      return i < Traits::size ? std::optional<std::size_t>(i) : std::nullopt;
    };
    ops.value = [](const void* p, std::size_t i) {
      return i < values.size() ? values[i](*static_cast<const host*>(p)) : nullptr;
    };
    if constexpr ((installable<I> && ...)) {
      static constexpr std::array writers{+[](host& h, void* p) {
        return Traits::template install<I>(h, *static_cast<element<I>*>(p));
      }...};
      static constexpr std::array mutable_values{+[](host& h) -> void* {
        if constexpr (requires {
                        {
                          Traits::template alternative<I>(h)
                        } -> detail::writable_element_pointer<element<I>>;
                      })
          return Traits::template alternative<I>(h);
        else
          return nullptr;
      }...};
      ops.emplace = [](void* p, std::size_t i, void* v) {
        return i < writers.size() && writers[i](*static_cast<host*>(p), v);
      };
      ops.mutable_value = [](void* p, std::size_t i) {
        return i < mutable_values.size() ? mutable_values[i](*static_cast<host*>(p)) : nullptr;
      };
    }
    return {ops, {Traits::size, [](const meta::type& owner, std::size_t i) noexcept {
                    return i < types.size() ? types[i](owner) : meta::type{};
                  }}};
  }
  static binding<variant> make() { return assemble(std::make_index_sequence<Traits::size>{}); }
};
} // namespace caors::meta::cap

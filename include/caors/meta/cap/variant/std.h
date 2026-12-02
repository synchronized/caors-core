// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_VARIANT_STD_H_
#define CAORS_META_CAP_VARIANT_STD_H_

#include "caors/meta/cap/variant/traits.h"

#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace caors::meta::cap {
/** @brief `std::variant` 的 variant-like 反射适配。 */
template <typename... Types> struct variant_traits<std::variant<Types...>> {
  using value_type = std::variant<Types...>;
  static constexpr bool enabled = (!std::is_volatile_v<Types> && ...);
  static constexpr bool is_variant = true;
  static constexpr std::size_t size = sizeof...(Types);

  template <std::size_t Index>
  using alternative_type =
      std::remove_cv_t<std::variant_alternative_t<Index, std::variant<Types...>>>;

  template <std::size_t I> static bool install(value_type& host, alternative_type<I>& candidate) {
    if constexpr (std::is_move_constructible_v<alternative_type<I>>)
      host.template emplace<I>(std::move(candidate));
    else
      host.template emplace<I>(std::as_const(candidate));
    return true;
  }

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "std.variant";
  }

  [[nodiscard]] static std::size_t index(const std::variant<Types...>& value) noexcept {
    return value.index();
  }

  template <std::size_t Index>
  [[nodiscard]] static const alternative_type<Index>*
  alternative(const std::variant<Types...>& value) noexcept {
    return std::get_if<Index>(&value);
  }

  template <std::size_t Index>
  [[nodiscard]] static alternative_type<Index>*
  mutable_alternative(std::variant<Types...>& value) noexcept {
    using raw_alternative_type = std::variant_alternative_t<Index, std::variant<Types...>>;
    if constexpr (std::is_const_v<raw_alternative_type>) {
      (void)value;
      return nullptr;
    } else {
      return std::get_if<Index>(&value);
    }
  }
};

} // namespace caors::meta::cap

#endif

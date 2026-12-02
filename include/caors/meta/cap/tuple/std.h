// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_TUPLE_STD_H_
#define CAORS_META_CAP_TUPLE_STD_H_

#include "caors/meta/cap/tuple/traits.h"

#include <cstddef>
#include <memory>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace caors::meta::cap {
/** @brief `std::tuple` 的 tuple-like 反射适配。 */
template <typename... Types> struct tuple_traits<std::tuple<Types...>> {
  static constexpr bool is_tuple = true;
  static constexpr std::size_t size = sizeof...(Types);

  template <std::size_t Index>
  using element_type = std::remove_cvref_t<std::tuple_element_t<Index, std::tuple<Types...>>>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "std.tuple";
  }

  template <std::size_t Index>
  [[nodiscard]] static const element_type<Index>*
  element(const std::tuple<Types...>& values) noexcept {
    return std::addressof(std::get<Index>(values));
  }

  template <std::size_t Index>
  [[nodiscard]] static element_type<Index>* mutable_element(std::tuple<Types...>& values) noexcept {
    using raw_element_type = std::tuple_element_t<Index, std::tuple<Types...>>;
    if constexpr (std::is_const_v<std::remove_reference_t<raw_element_type>>) {
      (void)values;
      return nullptr;
    } else {
      return std::addressof(std::get<Index>(values));
    }
  }
};

} // namespace caors::meta::cap

#endif

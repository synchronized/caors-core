// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_PAIR_STD_H_
#define CAORS_META_CAP_PAIR_STD_H_

#include "caors/meta/cap/pair/traits.h"

#include <cstddef>
#include <memory>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace caors::meta::cap {
/** @brief `std::pair` 的二元组反射适配。 */
template <typename First, typename Second> struct pair_traits<std::pair<First, Second>> {
  static constexpr bool is_pair = true;
  using first_type = std::remove_cvref_t<First>;
  using second_type = std::remove_cvref_t<Second>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept { return "std.pair"; }

  [[nodiscard]] static const first_type* first(const std::pair<First, Second>& values) noexcept {
    return std::addressof(values.first);
  }

  [[nodiscard]] static first_type* mutable_first(std::pair<First, Second>& values) noexcept {
    if constexpr (std::is_const_v<std::remove_reference_t<First>>) {
      (void)values;
      return nullptr;
    } else {
      return std::addressof(values.first);
    }
  }

  [[nodiscard]] static const second_type* second(const std::pair<First, Second>& values) noexcept {
    return std::addressof(values.second);
  }

  [[nodiscard]] static second_type* mutable_second(std::pair<First, Second>& values) noexcept {
    if constexpr (std::is_const_v<std::remove_reference_t<Second>>) {
      (void)values;
      return nullptr;
    } else {
      return std::addressof(values.second);
    }
  }
};

} // namespace caors::meta::cap

#endif

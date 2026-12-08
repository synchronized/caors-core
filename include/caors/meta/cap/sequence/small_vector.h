// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/small_vector.h"
#include "caors/meta/cap/sequence/bulk_model.h"
#include "caors/meta/cap/sequence/indexed_edit.h"
#include "caors/meta/cap/sequence/traits.h"

#include <cstddef>
#include <string_view>
#include <type_traits>

namespace caors::meta::cap {

/** @brief `caors::containers::small_vector` 的顺序容器反射适配。 */
template <typename T, std::size_t InlineCapacity>
struct sequence_traits<containers::small_vector<T, InlineCapacity>>
    : detail::indexed_edit<containers::small_vector<T, InlineCapacity>> {
  using value_type = containers::small_vector<T, InlineCapacity>;
  using bulk_adapter = detail::small_vector_replace<T, InlineCapacity>;
  static constexpr bool enabled = true;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static constexpr std::size_t inline_capacity = InlineCapacity;
  using element_type = std::remove_cv_t<T>;

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "caors.small_vector";
  }

  [[nodiscard]] static std::size_t
  size(const containers::small_vector<T, InlineCapacity>& values) noexcept {
    return values.size();
  }

  [[nodiscard]] static const element_type*
  element(const containers::small_vector<T, InlineCapacity>& values, std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type*
  mutable_element(containers::small_vector<T, InlineCapacity>& values, std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }
};

} // namespace caors::meta::cap

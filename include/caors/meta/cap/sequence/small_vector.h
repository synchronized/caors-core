// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_SMALL_VECTOR_H_
#define CAORS_META_CAP_SEQUENCE_SMALL_VECTOR_H_

#include "caors/base/small_vector.h"
#include "caors/meta/cap/sequence/indexed_edit.h"
#include "caors/meta/cap/sequence/traits.h"

#include <cstddef>
#include <string_view>
#include <type_traits>

namespace caors::meta::cap {

/** @brief `caors::base::small_vector` 的顺序容器反射适配。 */
template <typename T, std::size_t InlineCapacity>
struct sequence_traits<base::small_vector<T, InlineCapacity>>
    : detail::indexed_edit<base::small_vector<T, InlineCapacity>> {
  using value_type = base::small_vector<T, InlineCapacity>;
  static constexpr bool enabled = true;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static constexpr std::size_t inline_capacity = InlineCapacity;
  using element_type = std::remove_cv_t<T>;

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

  [[nodiscard]] static constexpr std::string_view type_name_prefix() noexcept {
    return "caors.small_vector";
  }

  [[nodiscard]] static std::size_t
  size(const base::small_vector<T, InlineCapacity>& values) noexcept {
    return values.size();
  }

  [[nodiscard]] static const element_type*
  element(const base::small_vector<T, InlineCapacity>& values, std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  [[nodiscard]] static element_type* mutable_element(base::small_vector<T, InlineCapacity>& values,
                                                     std::size_t index) noexcept {
    return index < values.size() ? &values[index] : nullptr;
  }

  static void clear(base::small_vector<T, InlineCapacity>& values) noexcept { values.clear(); }

  [[nodiscard]] static bool resize(base::small_vector<T, InlineCapacity>& values,
                                   std::size_t size) {
    if constexpr (std::is_default_constructible_v<T>) {
      values.resize(size);
      return true;
    } else {
      return false;
    }
  }

  [[nodiscard]] static bool append(base::small_vector<T, InlineCapacity>& values,
                                   const element_type& value) {
    if constexpr (meta::detail::meta_copy_constructible<T>::value) {
      values.push_back(value);
      return true;
    } else {
      return false;
    }
  }
};

} // namespace caors::meta::cap

#endif

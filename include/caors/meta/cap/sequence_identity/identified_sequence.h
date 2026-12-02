// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTITY_IDENTIFIED_SEQUENCE_H_
#define CAORS_META_CAP_SEQUENCE_IDENTITY_IDENTIFIED_SEQUENCE_H_

#include "caors/core/identified_sequence.h"
#include "caors/meta/cap/sequence_identity/traits.h"

namespace caors::meta::cap {

/** @brief Core 身份序列的稳定 GUID 适配。 */
template <typename T> struct sequence_identity_traits<core::identified_sequence<T>> {
  using value_type = core::identified_sequence<T>;
  using container = value_type;
  using element_type = T;
  static constexpr bool enabled = true;
  static base::guid identity_at(const container& c, std::size_t i) noexcept {
    return c.identity_at(i);
  }
  static std::optional<std::size_t> find_index(const container& c, base::guid id) noexcept {
    return c.find_index(id);
  }
  static bool insert_identified(container& c, std::size_t i, base::guid id, T& value)
    requires(std::is_move_constructible_v<T> || std::is_copy_constructible_v<T>)
  {
    if constexpr (std::is_move_constructible_v<T>)
      return c.emplace(i, id, std::move(value));
    else
      return c.emplace(i, id, std::as_const(value));
  }
};
} // namespace caors::meta::cap

#endif

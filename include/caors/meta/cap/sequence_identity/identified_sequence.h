// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/data/identified_sequence.h"
#include "caors/meta/cap/sequence_identity/traits.h"
#include <span>

namespace caors::meta::cap {

/** @brief Data 身份序列的稳定 GUID 适配。 */
template <typename T> struct sequence_identity_traits<caors::identified_sequence<T>> {
  using value_type = caors::identified_sequence<T>;
  using container = value_type;
  using element_type = T;
  static constexpr bool enabled = true;
  static identity::guid identity_at(const container& c, std::size_t i) noexcept {
    return c.identity_at(i);
  }
  static std::optional<std::size_t> find_index(const container& c, identity::guid id) noexcept {
    return c.find_index(id);
  }
  static bool replace_identified(container& dest, std::span<const identity::guid> ids,
                                 std::span<void* const> elements)
    requires(std::is_move_constructible_v<T> || std::is_copy_constructible_v<T>)
  {
    if (ids.size() != elements.size())
      return false;
    container staged(dest.get_allocator());
    for (std::size_t i = 0; i < ids.size(); ++i)
      if (!insert_identified(staged, i, ids[i], *static_cast<T*>(elements[i])))
        return false;
    dest = std::move(staged);
    return true;
  }
  static bool insert_identified(container& c, std::size_t i, identity::guid id, T& value)
    requires(std::is_move_constructible_v<T> || std::is_copy_constructible_v<T>)
  {
    if constexpr (std::is_move_constructible_v<T>)
      return c.emplace(i, id, std::move(value));
    else
      return c.emplace(i, id, std::as_const(value));
  }
};
} // namespace caors::meta::cap

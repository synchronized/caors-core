// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_SEQUENCE_IDENTIFIED_SEQUENCE_H_
#define CAORS_META_CAP_SEQUENCE_IDENTIFIED_SEQUENCE_H_

#include "caors/core/identified_sequence.h"
#include "caors/meta/cap/sequence/traits.h"

#include <span>

namespace caors::meta::cap {

/** @brief 带身份序列的完整适配。任何新增元素的操作均须提供 GUID。 */
template <typename T> struct sequence_traits<core::identified_sequence<T>> {
  using value_type = core::identified_sequence<T>;
  using container = core::identified_sequence<T>;
  using element_type = T;
  static constexpr bool enabled = true;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static constexpr std::string_view type_name_prefix() noexcept {
    return "caors.identified_sequence";
  }
  static std::size_t size(const container& c) noexcept { return c.size(); }
  static const T* element(const container& c, std::size_t i) noexcept {
    return c.find(c.identity_at(i));
  }
  static T* mutable_element(container& c, std::size_t i) noexcept {
    return c.find(c.identity_at(i));
  }
  static bool erase(container& c, std::size_t index) { return c.erase(c.identity_at(index)); }
  static bool move(container& c, std::size_t from, std::size_t to) {
    return c.move(c.identity_at(from), to);
  }
  static void clear(container& c) noexcept { c.clear(); }
  static bool resize(container& c, std::size_t n) noexcept { return c.size() == n; }
  static bool append(container&, const T&) noexcept { return false; }
};
} // namespace caors::meta::cap

#endif

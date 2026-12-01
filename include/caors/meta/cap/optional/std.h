// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_CAP_OPTIONAL_STD_H_
#define CAORS_META_CAP_OPTIONAL_STD_H_

#include "caors/meta/cap/optional/traits.h"
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
namespace caors::meta::cap {
/** @brief 标准 optional 的元素就地存储；重建或清空会使此前的借用失效。 */
template <typename T> struct optional_traits<std::optional<T>> {
  using value_type = std::optional<T>;
  using element_type = std::remove_const_t<T>;
  static constexpr bool enabled = !std::is_volatile_v<T>;
  static bool has_value(const value_type& host) noexcept { return host.has_value(); }
  static const element_type* value(const value_type& host) noexcept {
    return host ? std::addressof(*host) : nullptr;
  }
  static element_type* mutable_value(value_type& host) noexcept
    requires(!std::is_const_v<T>)
  {
    return host ? std::addressof(*host) : nullptr;
  }
  static bool reset(value_type& host) noexcept {
    host.reset();
    return true;
  }
  static bool emplace(value_type& host, element_type& candidate) {
    if constexpr (std::is_constructible_v<T, element_type&&>)
      host.emplace(std::move(candidate));
    else
      host.emplace(std::as_const(candidate));
    return true;
  }
};
} // namespace caors::meta::cap

#endif

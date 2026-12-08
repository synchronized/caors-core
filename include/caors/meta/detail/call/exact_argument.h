// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/call/argument.h"

namespace caors::meta::detail {

template <typename Parameter> [[nodiscard]] bool argument_matches(const argument& value) noexcept {
  using value_type = std::remove_cvref_t<Parameter>;
  if (!value.template matches_type<value_type>()) {
    return false;
  }

  if constexpr (std::is_rvalue_reference_v<Parameter>) {
    return value.rvalue() && value.writable() &&
           !std::is_const_v<std::remove_reference_t<Parameter>>;
  } else if constexpr (std::is_lvalue_reference_v<Parameter> &&
                       !std::is_const_v<std::remove_reference_t<Parameter>>) {
    return value.writable() && !value.rvalue();
  } else if constexpr (!std::is_reference_v<Parameter> &&
                       !std::is_copy_constructible_v<value_type>) {
    return value.rvalue() && value.writable();
  } else {
    return true;
  }
}

template <typename Parameter> decltype(auto) argument_value(const argument& value) {
  using value_type = std::remove_cvref_t<Parameter>;
  if constexpr (std::is_lvalue_reference_v<Parameter> &&
                !std::is_const_v<std::remove_reference_t<Parameter>>) {
    return *value.try_get_mutable<value_type>();
  } else if constexpr (std::is_lvalue_reference_v<Parameter> ||
                       (!std::is_reference_v<Parameter> &&
                        !std::is_move_constructible_v<value_type>)) {
    return *value.try_get<value_type>();
  } else if constexpr (std::is_rvalue_reference_v<Parameter> ||
                       !std::is_copy_constructible_v<value_type>) {
    return std::move(*value.try_get_mutable<value_type>());
  } else {
    if (value.rvalue())
      return value_type(std::move(*value.try_get_mutable<value_type>()));
    return value_type(*value.try_get<value_type>());
  }
}

// 拥有的候选值可直接移动，借用实参则遵循调用方授予的移动权限。
template <typename Parameter> decltype(auto) argument_value(any& candidate) {
  using value_type = std::remove_cvref_t<Parameter>;
  if constexpr (std::is_lvalue_reference_v<Parameter> &&
                !std::is_const_v<std::remove_reference_t<Parameter>>)
    return *candidate.try_cast<value_type>();
  else if constexpr (std::is_lvalue_reference_v<Parameter> ||
                     (!std::is_reference_v<Parameter> && !std::is_move_constructible_v<value_type>))
    return *candidate.try_cast<const value_type>();
  else
    return std::move(*candidate.try_cast<value_type>());
}

} // namespace caors::meta::detail

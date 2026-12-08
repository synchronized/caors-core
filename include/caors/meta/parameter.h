// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"
#include <type_traits>

namespace caors::meta {

/** @brief 原生方法与构造器签名中的形参传递方式。 */
enum class parameter_mode { value, const_reference, rvalue_reference, mutable_reference };

/** @brief 原生形参的类型身份和传递方式。 */
struct parameter_descriptor {
  type_id native;
  parameter_mode mode;
  friend bool operator==(const parameter_descriptor&, const parameter_descriptor&) = default;
};

namespace detail {
template <typename Parameter> constexpr parameter_mode parameter_mode_of() {
  if constexpr (std::is_lvalue_reference_v<Parameter>)
    return std::is_const_v<std::remove_reference_t<Parameter>> ? parameter_mode::const_reference
                                                               : parameter_mode::mutable_reference;
  else if constexpr (std::is_rvalue_reference_v<Parameter>)
    return parameter_mode::rvalue_reference;
  else
    return parameter_mode::value;
}
} // namespace detail

} // namespace caors::meta

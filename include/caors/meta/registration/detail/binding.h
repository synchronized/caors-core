// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/binding.h"

namespace caors::meta::registration::detail {

/** @brief 类型声明和扩展使用相同的协议校验规则。 */
template <typename C> [[nodiscard]] bool valid_binding(cap::binding<C>& binding) {
  if constexpr (requires { C::validate(binding); })
    return static_cast<bool>(C::validate(binding));
  else
    return true;
}

} // namespace caors::meta::registration::detail

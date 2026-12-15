// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/detail/scalar_declarations.h"
#include "caors/identity/detail/standard_declarations.h"

#include <string_view>
#include <type_traits>

namespace caors {

/** @brief 忽略顶层 cv/ref 读取声明，不查注册表，也不合成名称。 */
template <typename T> [[nodiscard]] constexpr type_declaration declared_type() noexcept {
  return type_declaration_traits<std::remove_cvref_t<T>>::value;
}

/** @brief 读取声明的持久身份，未指定时返回 nil。 */
template <typename T> [[nodiscard]] constexpr stable_type_id declared_stable_type_id() noexcept {
  return declared_type<T>().stable_id;
}

/** @brief 读取声明名称，未指定时返回空视图。 */
template <typename T> [[nodiscard]] constexpr std::string_view declared_type_name() noexcept {
  return declared_type<T>().name;
}

} // namespace caors

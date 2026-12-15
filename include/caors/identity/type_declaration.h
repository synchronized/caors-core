// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"

#include <string_view>
#include <type_traits>

namespace caors {

/** @brief 类型的编译期声明。名称文本须具有静态存储期，空字段表示未声明。 */
struct type_declaration {
  stable_type_id stable_id{};
  std::string_view name{};
};

/** @brief 在首次查询前特化 value，可仅指定名称或持久身份。 */
template <typename T> struct type_declaration_traits {
  static constexpr type_declaration value{};
};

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

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_guid.h"

#include <string_view>
#include <type_traits>

namespace caors::identity {

/** @brief 游戏可特化 value 来声明类型名，名称文本须具有静态存储期。 */
template <typename T> struct type_name_traits;

/** @brief 读取忽略顶层 cv/ref 的类型名。仅含本头时，须先提供对应的名称特化。 */
template <typename T> [[nodiscard]] constexpr std::string_view declared_type_name() noexcept {
  return type_name_traits<std::remove_cvref_t<T>>::value;
}

} // namespace caors::identity

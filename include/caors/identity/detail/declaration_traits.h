// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/stable_type_id.h"

#include <string_view>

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

} // namespace caors

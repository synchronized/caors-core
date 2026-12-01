// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_STRING_H_
#define CAORS_BASE_STRING_H_

#include "caors/base/allocator.h"

#include <string>
#include <string_view>

namespace caors::base {

/** @brief 连续字符容器，默认分配器使用固定 Runtime 资源。 */
template <typename Char, typename Traits = std::char_traits<Char>, typename Alloc = allocator<Char>>
using basic_string = std::basic_string<Char, Traits, Alloc>;
/** @brief 按 UTF-8 约定使用的字节串；不对每次修改校验编码。 */
using string = basic_string<char>;
/** @brief 非拥有的字节视图，底层字符必须在访问期间有效。 */
using string_view = std::string_view;

} // namespace caors::base

#endif

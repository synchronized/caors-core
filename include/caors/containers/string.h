// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/memory/resource/allocator.h"

#include <functional>
#include <string>
#include <string_view>

namespace caors::containers {

/** @brief 连续字符容器，默认分配器使用固定 Runtime 资源。 */
template <typename Char, typename Traits = std::char_traits<Char>,
          typename Alloc = caors::memory::allocator<Char>>
using basic_string = std::basic_string<Char, Traits, Alloc>;
/** @brief 按 UTF-8 约定使用的字节串；不对每次修改校验编码。 */
using string = basic_string<char>;
/** @brief 非拥有的字节视图，底层字符必须在访问期间有效。 */
using string_view = std::string_view;

/** @brief 使用指定资源创建空字符串，空指针选择 Runtime 的固定默认资源。 */
[[nodiscard]] inline string make_string(caors::memory::memory_resource* resource = nullptr) {
  return string{caors::memory::allocator<char>{resource}};
}

} // namespace caors::containers

namespace caors {

/** @brief UTF-8 字节串的简写。 */
using containers::string;

} // namespace caors

/** @brief 按字符内容散列，忽略分配资源。 */
template <> struct std::hash<caors::containers::string> {
  std::size_t operator()(const caors::containers::string& text) const noexcept {
    return std::hash<std::string_view>{}(text);
  }
};

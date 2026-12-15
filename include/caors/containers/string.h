// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string_fwd.h"
#include "caors/memory/allocator.h"

#include <functional>
#include <string>
#include <string_view>

namespace caors {

/** @brief 使用指定资源创建空字符串，空指针选择 Runtime 的固定默认资源。 */
[[nodiscard]] inline string make_string(caors::memory_resource* resource = nullptr) {
  return string{caors::allocator<char>{resource}};
}

} // namespace caors

/** @brief 按字符内容散列，忽略分配资源。 */
template <> struct std::hash<caors::string> {
  std::size_t operator()(const caors::string& text) const noexcept {
    return std::hash<std::string_view>{}(text);
  }
};

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <cstddef>

namespace caors::meta::detail {

// 下标只在所属登记记录内有效。方法用重载组和组内位置定位，不依赖存储地址。
using property_index = std::size_t;
using construction_index = std::size_t;
using enum_value_index = std::size_t;

struct method_index {
  std::size_t group{};
  std::size_t overload{};
};

} // namespace caors::meta::detail

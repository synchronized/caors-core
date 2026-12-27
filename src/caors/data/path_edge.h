// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/data/path.h"

namespace caors::detail {
// 子节点借用父值，index 对应容器在逻辑值中的存储顺序。
struct path_edge {
  const value* child;
  std::size_t index;
};
result<path_edge, path_errc> locate_edge(const value& parent, const value_step& step);
} // namespace caors::detail

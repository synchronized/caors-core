// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <cstddef>
#include <cstdint>

namespace caors::serialization::messagepack {

/** @brief MessagePack DOM 解析限制。 */
struct options {
  /** @brief 允许的最大容器嵌套深度；0 表示不限制。 */
  std::uint32_t max_parse_depth = 64;
  /** @brief 单个字符串允许的最大字节数；0 表示不限制。 */
  std::size_t max_string_size = 64U * 1024U * 1024U;
  /** @brief 单个数组或 map 允许的最大元素数量；0 表示不限制。 */
  std::size_t max_container_size = 16U * 1024U * 1024U;
};

} // namespace caors::serialization::messagepack

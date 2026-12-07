// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/core/value/value.h"

namespace caors::serialization {
/** @brief 逻辑格式的输入输出预算，根节点深度为 1，映射的键和值分别计数。 */
struct value_format_limits {
  std::size_t max_bytes = 64U * 1024U * 1024U;
  std::size_t max_nodes = 1024U * 1024U;
  /** @brief 本次读写允许的逻辑深度。超过预算返回 recursion_limit，设置大于 256 返回 invalid_argument。 */
  std::size_t max_depth = 64;
  std::size_t max_container_items = 1024U * 1024U;
  std::size_t max_string_bytes = 64U * 1024U * 1024U;
  std::size_t max_binary_bytes = 64U * 1024U * 1024U;
  /** @brief 按契约读普通格式时可跳过未知字段，仍校验其物理结构并计入预算。 */
  bool ignore_unknown_fields = false;
};

/** @brief 读取格式失败时的原因与输入字节偏移。 */
struct value_format_error {
  error cause;
  std::size_t offset;
};
} // namespace caors::serialization

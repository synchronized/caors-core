// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_VALUE_JSON_H_
#define CAORS_SERIALIZATION_VALUE_JSON_H_

#include "caors/core/value/value.h"

namespace caors::serialization {

/** @brief 自描述 JSON 的格式预算，根节点深度为 1，映射的键和值分别计数。 */
struct value_json_limits {
  std::size_t max_bytes = 64U * 1024U * 1024U;
  std::size_t max_nodes = 1024U * 1024U;
  std::size_t max_depth = 64;
  std::size_t max_container_items = 1024U * 1024U;
  std::size_t max_string_bytes = 64U * 1024U * 1024U;
  std::size_t max_binary_bytes = 64U * 1024U * 1024U;
};

/** @brief 将不可变值写为 UTF-8 的 caors.value v1 自描述文档。
 * 深度预算最高为 256。非法 UTF-8、超出预算或参数错误均返回失败，成功时结果独立拥有全文。
 */
[[nodiscard]] CAORS_API result<base::string> encode_value_json(const core::value& root,
                                                               value_json_limits limits = {});

/** @brief 格式读取失败，offset 为原文从零开始的字节位置。 */
struct value_json_error {
  error cause;
  std::size_t offset;
};

/** @brief 严格读取 caors.value v1 文档。字段次序自由，拒绝重复字段、未知种类与越界数据。 */
[[nodiscard]] CAORS_API result<core::value, value_json_error>
decode_value_json(std::string_view text, value_json_limits limits = {});

} // namespace caors::serialization

#endif

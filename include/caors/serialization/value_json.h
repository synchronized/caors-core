// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_VALUE_JSON_H_
#define CAORS_SERIALIZATION_VALUE_JSON_H_

#include "caors/serialization/data_schema.h"

namespace caors::serialization {

using value_json_limits = value_format_limits;

/** @brief 将不可变值写为 UTF-8 的 caors.value v1 自描述文档。
 * 深度预算最高为 256。非法 UTF-8、超出预算或参数错误均返回失败，成功时结果独立拥有全文。
 */
[[nodiscard]] CAORS_API result<base::string> encode_value_json(const core::value& root,
                                                               value_json_limits limits = {});

/** @brief 格式读取失败，offset 为原文从零开始的字节位置。 */
using value_json_error = value_format_error;

/** @brief 严格读取 caors.value v1 文档。字段次序自由，拒绝重复字段、未知种类与越界数据。 */
[[nodiscard]] CAORS_API result<core::value, value_json_error>
decode_value_json(std::string_view text, value_json_limits limits = {});

/** @brief 按源契约读取普通 JSON。文档无需内嵌类型信息；错误位置为输入字节偏移。 */
[[nodiscard]] CAORS_API result<core::value, value_json_error>
decode_value_json(const data_schema& schema, std::string_view text, value_json_limits limits = {});
/** @brief 校验后按契约写普通 JSON，opaque 载荷使用局部自描述信封。 */
[[nodiscard]] CAORS_API result<base::string, schema_error>
encode_value_json(const data_schema& schema, const core::value& value,
                  value_json_limits limits = {});

} // namespace caors::serialization

#endif

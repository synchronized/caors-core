// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/containers/string.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/json/options.h"
#include "caors/serialization/types.h"

namespace caors::serialization::json {

/** @brief 解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse(std::string_view text);

/** @brief 按格式选项解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse(std::string_view text, options settings);

/** @brief 在指定暂存资源上解析；记录、序列和字符串的结果独立于该资源。 */
[[nodiscard]] CAORS_API value_result parse(std::string_view text, options settings,
                                           caors::memory_resource* scratch_resource);

/** @brief 将不可变值写为 UTF-8 的 caors.value 自描述文档，含集合时使用 v2，其他使用 v1。
 * 深度预算最高为 256。非法 UTF-8、超出预算或参数错误均返回失败，成功时结果独立拥有全文。
 */
[[nodiscard]] CAORS_API result<caors::string> encode(const caors::value& root,
                                                          value_format_limits limits = {});

/** @brief 严格读取 caors.value v1 或 v2 文档。字段次序自由，拒绝重复字段、未知种类与越界数据。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(std::string_view text, value_format_limits limits = {});

/** @brief 按源契约读取普通 JSON。文档无需内嵌类型信息；错误位置为输入字节偏移。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(const data_schema& schema, std::string_view text, value_format_limits limits = {});
/** @brief 校验后按契约写普通 JSON，opaque 载荷使用局部自描述信封。 */
[[nodiscard]] CAORS_API result<caors::string, schema_error>
encode(const data_schema& schema, const caors::value& value, value_format_limits limits = {});

} // namespace caors::serialization::json

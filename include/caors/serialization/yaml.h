// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/data_schema.h"

namespace caors::serialization::yaml {
/** @brief 将不可变值写为单行 YAML 流式集合，带 caors.value 自描述信息。结果独立拥有文本。 */
[[nodiscard]] CAORS_API result<caors::string> encode(const caors::value& root,
                                                     value_format_limits limits = {});
/** @brief 读取单文档 YAML 子集的自描述值。错误偏移按输入字节计，注释和排版不进入结果。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(std::string_view text, value_format_limits limits = {});
/** @brief 校验契约并写出普通 YAML，字符串使用双引号。 */
[[nodiscard]] CAORS_API result<caors::string, schema_error>
encode(const data_schema& schema, const caors::value& root, value_format_limits limits = {});
/** @brief 按契约解释标量，返回独立拥有的值。输入仅在调用期间借用。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(const data_schema& schema, std::string_view text, value_format_limits limits = {});
/** @brief 以两格缩进写出块式自描述文档。 */
[[nodiscard]] CAORS_API result<caors::string> encode_block(const caors::value& root,
                                                           value_format_limits limits = {});
/** @brief 按契约写出适合手工编辑的块式文档。 */
[[nodiscard]] CAORS_API result<caors::string, schema_error>
encode_block(const data_schema& schema, const caors::value& root, value_format_limits limits = {});
} // namespace caors::serialization::yaml

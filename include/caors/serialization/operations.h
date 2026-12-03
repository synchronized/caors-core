// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_OPERATIONS_H_
#define CAORS_SERIALIZATION_OPERATIONS_H_

#include "caors/serialization/cap/codec/std.h"
#include "caors/serialization/detail/field_writer.h"
#include "caors/serialization/dom_reader.h"
#include "caors/serialization/json_reader.h"
#include "caors/serialization/json_writer.h"
#include "caors/serialization/messagepack.h"
#include "caors/serialization/plan_io.h"
#include "caors/serialization/schema_query.h"

#include <string_view>

namespace caors::serialization {

/** @brief 将不可变值写入指定后端。 */
[[nodiscard]] CAORS_API error write_value_to(field_writer& writer, const core::value& value);

/** @brief 解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text);

/** @brief 按格式选项解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options);

/** @brief 在指定暂存资源上解析；记录、序列和字符串的结果独立于该资源。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options,
                                                memory_resource* scratch_resource);

} // namespace caors::serialization

namespace caors {

using serialization::read_json_from;
using serialization::read_messagepack_from;
using serialization::to_json;
using serialization::to_messagepack;

} // namespace caors

#endif

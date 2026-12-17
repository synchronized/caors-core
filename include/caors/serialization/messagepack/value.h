// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/messagepack/options.h"
#include "caors/serialization/data_schema.h"
#include "caors/serialization/types.h"
#include "caors/serialization/bytes.h"

namespace caors::serialization::messagepack {

/** @brief 将 DOM 值编码为标准 MessagePack 字节。集合写为数组，parse 按位置序列读回。 */
[[nodiscard]] CAORS_API byte_buffer_result
encode_plain(const caors::value& value, caors::memory_resource* result_resource = nullptr);

/** @brief 将完整根值解析为不可变值。字符串键映射成为记录，重复名称或不可表示的键返回错误。
 * scratch_resource 仅用于本次解析，返回值独立拥有载荷。
 */
[[nodiscard]] CAORS_API value_result
parse(std::span<const std::byte> bytes, options settings = {},
      caors::memory_resource* scratch_resource = nullptr);

/** @brief 使用显式历史契约写普通 MessagePack。具名记录使用字段名作键。 */
[[nodiscard]] CAORS_API result<caors::shared_byte_buffer>
encode(const data_schema& schema, const caors::value& value, value_format_limits limits = {});
/** @brief 使用显式契约读普通 MessagePack，恢复逻辑数值的确切种类和记录身份。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(const data_schema& schema, std::span<const std::byte> bytes,
       value_format_limits limits = {});
/** @brief 写出自描述 MessagePack，含集合时使用 v2，其他使用 v1。结果独立持有字节。 */
[[nodiscard]] CAORS_API result<caors::shared_byte_buffer> encode(const caors::value& value,
                                                                value_format_limits limits = {});
/** @brief 读取一个完整自描述 MessagePack 根。保留数值种类、GUID、序列身份及分支。 */
[[nodiscard]] CAORS_API result<caors::value, value_format_error>
decode(std::span<const std::byte> bytes, value_format_limits limits = {});

} // namespace caors::serialization::messagepack

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/serialization/value_format.h"

namespace caors::serialization {
class data_schema;
/** @brief 使用显式历史契约写普通 MessagePack。具名记录使用字段名作键。 */
[[nodiscard]] CAORS_API result<core::shared_byte_buffer>
encode_value_messagepack(const data_schema& schema, const core::value& value,
                         value_format_limits limits = {});
/** @brief 使用显式契约读普通 MessagePack，恢复逻辑数值的确切种类和记录身份。 */
[[nodiscard]] CAORS_API result<core::value, value_format_error>
decode_value_messagepack(const data_schema& schema, std::span<const std::byte> bytes,
                         value_format_limits limits = {});
/** @brief 写出 caors.value 第 1 版的自描述 MessagePack，返回独立持有的字节。 */
[[nodiscard]] CAORS_API result<core::shared_byte_buffer>
encode_value_messagepack(const core::value& value, value_format_limits limits = {});
/** @brief 读取一个完整自描述 MessagePack 根。保留数值种类、GUID、序列身份及分支。 */
[[nodiscard]] CAORS_API result<core::value, value_format_error>
decode_value_messagepack(std::span<const std::byte> bytes, value_format_limits limits = {});
} // namespace caors::serialization

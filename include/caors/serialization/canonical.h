// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/sha256.h"
#include "caors/serialization/data_schema.h"

namespace caors::serialization::canonical_v1 {
/** @brief 按逻辑相等规则生成自描述 MessagePack v1，含集合时返回
 * unsupported。结果拥有字节。限额与普通自描述编码相同。 */
[[nodiscard]] CAORS_API result<shared_byte_buffer> encode(const value& input,
                                                          value_format_limits limits = {});

/** @brief 对根可达契约的规范文档计算带域前缀的 SHA-256。只描述快照中可见的契约。 */
[[nodiscard]] CAORS_API result<caors::sha256_digest> fingerprint(const data_schema& schema);

/** @brief 即使版本相同也核对契约摘要。不符返回 schema_mismatch，计算失败保留原错误。 */
[[nodiscard]] CAORS_API error check_fingerprint(const data_schema& schema,
                                                const caors::sha256_digest& expected);
} // namespace caors::serialization::canonical_v1

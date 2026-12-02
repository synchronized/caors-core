// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/bytes.h"
#include "caors/serialization/plan_set.h"

namespace caors::serialization {
/** @brief 用冻结计划写出普通配置 JSON，返回的文本拥有其数据。 */
[[nodiscard]] CAORS_API result<base::string, plan_error>
to_json(const plan& compiled, meta::const_any_ref host, execution_options options = {});

/** @brief 按冻结计划读取普通配置 JSON。解析或预检失败时保留宿主原值。 */
[[nodiscard]] CAORS_API result<void, plan_error> read_json_from(const plan& compiled,
                                                                const meta::any_ref& host,
                                                                std::string_view text,
                                                                execution_options options = {});

/** @brief 按冻结计划编码普通配置，返回独立持有的 MessagePack 字节。 */
[[nodiscard]] CAORS_API result<byte_buffer, plan_error>
to_messagepack(const plan& compiled, meta::const_any_ref root, execution_options options = {});

/** @brief 从单个完整 MessagePack 根值原地恢复配置；解析或预检失败时保留目标。 */
[[nodiscard]] CAORS_API result<void, plan_error>
read_messagepack_from(const plan& compiled, const meta::any_ref& target,
                      std::span<const std::byte> bytes, execution_options options = {});
} // namespace caors::serialization

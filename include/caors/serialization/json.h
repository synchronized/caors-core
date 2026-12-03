// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/json_options.h"
#include "caors/serialization/types.h"

#include <string_view>

namespace caors::serialization {

/** @brief 解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text);

/** @brief 按格式选项解析 JSON 文本为不可变值。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options);

/** @brief 在指定暂存资源上解析；记录、序列和字符串的结果独立于该资源。 */
[[nodiscard]] CAORS_API value_result parse_json(std::string_view text, json_options options,
                                                memory_resource* scratch_resource);

} // namespace caors::serialization

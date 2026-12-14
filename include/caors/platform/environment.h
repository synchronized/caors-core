// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/export.h"
#include "caors/base/result.h"

#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace caors::platform {

/** @brief 读取进程环境中的 UTF-8 值。缺失返回空 optional，已设置的空值返回空字符串。
 * 名称不得为空或含 NUL、等号。非法编码与系统失败返回错误，成功结果持有独立副本。
 * 建议启动时读取，调用方须避免其他线程同时修改环境。Web 只查询虚拟进程环境。
 */
[[nodiscard]] CAORS_API result<std::optional<std::string>, std::error_code>
read_environment(std::string_view name);

} // namespace caors::platform

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/string.h"
#include "caors/base/vector.h"
#include "caors/base/type_id.h"

#include <string_view>

namespace caors::base {

/** @brief 进程内已分配的类型编号及其编译器名称。 */
struct identity_debug_record {
  type_id id{};
  string canonical_name{};
};

/** @brief 复制当前运行时的类型编号快照，包含已取号的能力协议。 */
[[nodiscard]] CAORS_API vector<identity_debug_record> identity_debug_snapshot();

/** @brief 按类型编号借用进程生命周期内的编译器名称，未命中返回空视图。 */
[[nodiscard]] CAORS_API std::string_view find_identity_debug_name(type_id id) noexcept;

/** @brief 按编译器名称查询已有编号，未命中返回无效编号。 */
[[nodiscard]] CAORS_API type_id find_identity_debug_id(std::string_view canonical_name) noexcept;

} // namespace caors::base

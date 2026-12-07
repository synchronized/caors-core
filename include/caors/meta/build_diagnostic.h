// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/runtime/string_name.h"
#include "caors/identity/runtime/type_id.h"
#include "caors/meta/error.h"

#include <optional>

namespace caors::meta {
/** @brief 注册代冻结失败的位置。未涉及的名称和身份字段为空，诊断可在构建器销毁后读取。 */
struct build_diagnostic {
  error cause{};
  type_id target{};
  string_name name{};
  string_name property{};
  type_id annotation{};
  type_id capability{};
  type_id related{};
  /** @brief 出错扩展按成功 commit 顺序的零基下标。 */
  std::optional<std::size_t> extension{};
  /** @brief 重复键的首次扩展下标；与正式声明冲突时为空。 */
  std::optional<std::size_t> previous_extension{};
};
} // namespace caors::meta

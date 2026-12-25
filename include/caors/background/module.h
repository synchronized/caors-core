// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/background/operation.h"

#include <string_view>

namespace caors::background {
/** @brief 借用模块声明，操作表、清单和脚本文件名在服务构造期间保持有效。 */
struct module {
  std::span<const operation> operations;
  std::string_view manifest{};
  std::string_view worker{};
};
} // namespace caors::background

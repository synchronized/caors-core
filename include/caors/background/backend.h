// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/executor_ref.h"

#include <string>
#include <variant>

namespace caors::background {
/** @brief 借用宿主执行器，执行器必须持续推进至所有关联服务排空。 */
struct native_backend {
  executor_ref executor;
};

/** @brief 每个服务独立启动 Worker。仅单线程 Web 支持，其他平台构造服务时拒绝。 */
struct web_backend {
  /** @brief 相对于页面的脚本目录，默认同目录，末尾斜杠可省略。 */
  std::string worker_directory{};
  /** @brief 启动和每次计算分别使用的超时毫秒数。 */
  unsigned timeout_ms = 10000;
};

/** @brief 可复用的执行环境配置，不共享请求或 Worker。 */
using backend = std::variant<native_backend, web_backend>;
} // namespace caors::background

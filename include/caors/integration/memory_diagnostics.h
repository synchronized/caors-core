// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/diagnostics/logger.h"
#include "caors/memory/debug_tracking.h"

namespace caors::integration {

/** @brief 在资源静止时将分配事件接入 debug 级日志，替换原观察器。传 nullptr 注销。
 * logger 和接收端须活过所有在途通知；多线程分配时接收端须支持并发。 */
CAORS_API void set_memory_logger(memory::debug_tracking_resource& resource,
                                 diagnostics::logger* logger) noexcept;

} // namespace caors::integration

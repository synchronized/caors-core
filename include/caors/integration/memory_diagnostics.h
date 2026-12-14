// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/diagnostics/logger.h"
#include "caors/diagnostics/trace_buffer.h"
#include "caors/memory/debug_tracking.h"

namespace caors::integration {

/** @brief 在资源静止时将分配事件接入 debug 级日志，替换原观察器。传 nullptr 注销。
 * logger 和接收端须活过所有在途通知；多线程分配时接收端须支持并发。 */
CAORS_API void set_memory_logger(caors::debug_tracking_resource& resource,
                                 diagnostics::logger* logger) noexcept;

/** @brief 静止期安装的分配追踪配置，配置与缓冲须活过所有通知，使用期间不可修改。 */
struct memory_trace {
  diagnostics::trace_buffer& buffer;
  diagnostics::capture_id session;
  diagnostics::trace_context context{};
};

/** @brief 替换单个调试资源的观察器，按捕获代写入分配和归还瞬时事件，空指针注销。 */
CAORS_API void set_memory_trace(debug_tracking_resource& resource, memory_trace* target) noexcept;

/** @brief 独立于分配及模块的存活记录，地址只作数值标记。文本按字节保存，以零结尾。 */
struct allocation_snapshot {
  std::uintptr_t address{};
  std::size_t size{}, alignment{};
  std::uint_least32_t line{}, column{};
  std::array<char, 96> label{};
  std::array<char, 256> file{}, function{};
  bool truncated{};
};
/** @brief 容量不足或任一文本截断时，报告不完整，不能视为无泄漏。 */
struct leak_report {
  std::size_t total{}, written{}, truncated{};
  [[nodiscard]] bool complete() const noexcept { return written == total && !truncated; }
};
/** @brief 在源记录锁内复制到调用方预留的独立存储，不分配，不经日志转发。 */
[[nodiscard]] CAORS_API leak_report capture_leaks(const debug_tracking_resource& resource,
                                                  std::span<allocation_snapshot> output) noexcept;
} // namespace caors::integration

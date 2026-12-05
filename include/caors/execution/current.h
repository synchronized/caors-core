// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/config.h"
#include "caors/execution/executor_ref.h"

#include <cstddef>
#include <optional>

namespace caors::execution {

class thread_pool;

/** @brief 执行当前线程的池及其从零开始的 worker 编号。池的地址仅在其生命周期内有效。 */
struct worker_info {
  const thread_pool* pool;
  std::size_t index;
};

/** @brief 返回本线程最内层正在执行工作项的 CAORS 执行器。没有工作项时为空。
 * 返回的句柄借用执行器，保存或投递前须确保执行器仍存活。 */
[[nodiscard]] CAORS_API std::optional<executor_ref> current_executor() noexcept;

/** @brief 返回本线程所属的 Execution 线程池 worker。池外为空，嵌套轮询不改变 worker。 */
[[nodiscard]] CAORS_API std::optional<worker_info> current_worker() noexcept;

} // namespace caors::execution

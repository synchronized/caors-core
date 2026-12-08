// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <chrono>

namespace caors::execution {

/** @brief 同步观察执行器中一次实际工作项调用。多个 worker 可并发使用同一观察器。 */
class work_observer {
public:
  virtual ~work_observer() = default;
  /** @brief 在工作项返回后、队列锁外、执行该任务的线程上报告起止单调时间。不含排队和捕获析构。 */
  virtual void completed(std::chrono::steady_clock::time_point begin,
                         std::chrono::steady_clock::time_point end) noexcept = 0;
};

} // namespace caors::execution

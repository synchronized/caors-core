// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_BASE_CLOCK_H_
#define CAORS_BASE_CLOCK_H_

#include <chrono>

namespace caors::base {

/** @brief 单调时钟，用于计算耗时和截止时间。时间点只在同一时钟域内比较。 */
using steady_clock = std::chrono::steady_clock;

/** @brief 系统时钟，用于日历时间与跨进程时间戳。校时可能导致时间回退。 */
using system_clock = std::chrono::system_clock;

} // namespace caors::base

#endif

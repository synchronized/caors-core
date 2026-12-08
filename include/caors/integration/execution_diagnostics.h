// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/diagnostics/trace.h"
#include "caors/execution/work_observer.h"

namespace caors::integration {

/** @brief 将工作项执行区间转发到指定接收端。借用的名称和接收端须活过观察器，
 * 观察器须活过执行器的在途任务。多个执行器可分别命名。 */
class execution_trace final : public execution::work_observer {
public:
  execution_trace(diagnostics::trace_sink& sink, std::string_view name) noexcept
      : sink_(sink), name_(name) {}
  void completed(std::chrono::steady_clock::time_point begin,
                 std::chrono::steady_clock::time_point end) noexcept override {
    sink_.record(name_, begin, end);
  }

private:
  diagnostics::trace_sink& sink_;
  std::string_view name_;
};

} // namespace caors::integration

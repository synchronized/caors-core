// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/diagnostics/counter.h"
#include "caors/diagnostics/trace.h"
#include "caors/jobs/scheduler.h"

namespace caors::integration {
/** @brief 跨节点累计时长，各读数独立，并行节点重叠部分重复计入。 */
struct job_metrics {
  diagnostics::counter_snapshot executed, failed, dependency_ns, queue_ns, execution_ns;
};

/** @brief 统计实际节点调用。可选共享接收端只记录节点执行区间，等待时间单独累计。 */
class job_trace final : public jobs::job_observer {
public:
  explicit job_trace(std::shared_ptr<diagnostics::trace_sink> sink = {}) : sink_(std::move(sink)) {}
  void completed(const jobs::job_sample& sample) noexcept override {
    auto elapsed = [](auto begin, auto end) {
      return static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count());
    };
    if (sample.has_wait_times) {
      dependency_.add(elapsed(sample.admitted, sample.ready));
      queue_.add(elapsed(sample.ready, sample.begin));
    }
    execution_.add(elapsed(sample.begin, sample.end));
    executed_.add();
    if (sample.failed)
      failed_.add();
    if (sink_)
      sink_->record("jobs.node", sample.begin, sample.end);
  }
  /** @brief 读取饱和计数。需要同一批次的完整结果时先排空调度器。 */
  [[nodiscard]] job_metrics snapshot() const noexcept {
    return {executed_.snapshot(), failed_.snapshot(), dependency_.snapshot(), queue_.snapshot(),
            execution_.snapshot()};
  }

private:
  std::shared_ptr<diagnostics::trace_sink> sink_;
  diagnostics::counter executed_, failed_, dependency_, queue_, execution_;
};
} // namespace caors::integration

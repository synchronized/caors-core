// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/executor_ref.h"
#include "caors/jobs/graph.h"

namespace caors::jobs {
namespace detail {
struct scheduler_state;
}
/** @brief 一次图执行的状态。失败和取消都须等待已经开始的节点退出。 */
enum class job_status { pending, running, succeeded, cancelled, failed };
/** @brief 可复制的执行句柄；丢弃句柄不会取消图。 */
class CAORS_API job_run {
public:
  /** @brief 所有已开始的节点都已退出且图已进入终态时返回 true。 */
  bool ready() const noexcept;
  /** @brief 取得本次运行的状态快照。 */
  job_status status() const noexcept;
  /** @brief 请求跳过待执行节点，首次成功发出请求时返回 true。 */
  bool request_cancel() const noexcept;
  /** @brief 仅供原生外部线程阻塞等待。 */
  [[nodiscard]] result<job_status, job_error> wait() const;
  /** @brief 锁外调用一次；若已结束，在登记线程上立即调用。 */
  void on_complete(core::unique_function<void(job_status) noexcept> callback) const;

private:
  friend class scheduler;
  explicit job_run(std::shared_ptr<detail::run_state> state) : state_(std::move(state)) {}
  std::shared_ptr<detail::run_state> state_;
};
/** @brief 在借用的执行器上分批驱动静态图，宿主也可显式协助执行。 */
class CAORS_API scheduler {
public:
  /** @brief batch_size 限制每轮节点数，max_pumps 限制每个图同时排入执行器的轮数，均须为正。 */
  explicit scheduler(execution::executor_ref target, std::size_t batch_size = 32,
                     std::size_t max_pumps = 2);
  scheduler(const scheduler&) = delete;
  scheduler& operator=(const scheduler&) = delete;
  ~scheduler();
  /** @brief 为所有拓扑批次预留续体许可；失败时不执行节点，可重试。 */
  [[nodiscard]] result<job_run, job_error> submit(const job_graph& graph);
  /** @brief 关闭新接纳，已经提交的图继续运行。 */
  void close() noexcept;
  /** @brief 检查活动图和已排队的自动执行轮次是否都已清理。 */
  bool drained() const noexcept;
  /** @brief 调用线程最多执行 budget 个就绪节点，允许协助不同的图。 */
  std::size_t pump(std::size_t budget) noexcept;
  /** @brief 原生外部线程协助执行至指定图结束。Web 或作业内调用返回 forbidden。 */
  [[nodiscard]] result<job_status, job_error> help_until(const job_run& run);

private:
  std::shared_ptr<detail::scheduler_state> state_;
};
} // namespace caors::jobs

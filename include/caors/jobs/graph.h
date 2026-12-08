// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/core/unique_function.h"
#include "caors/memory/memory_resource.h"
#include <atomic>
#include <memory>
#include <vector>

namespace caors::jobs {
namespace detail {
struct graph_data;
struct run_state;
struct node_execution;
}
/** @brief 图构建、调度接纳或等待失败的原因。 */
enum class job_error {
  invalid,
  cycle,
  duplicate_edge,
  busy,
  full,
  closed,
  forbidden,
  out_of_memory
};
/** @brief 单个节点在本次执行中的协作取消和失败入口，仅在调用期间有效。 */
class CAORS_API job_context {
public:
  /** @brief 查询本节点是否已标记失败，或整张图是否已请求取消。 */
  bool stop_requested() const noexcept;
  /** @brief 标记本节点失败。其依赖后继会跳过，独立分支可继续。 */
  void fail() noexcept;
  /** @brief 借用节点执行线程的临时资源。回调返回前须销毁临时对象，借用不得传给其他线程或后继。 */
  [[nodiscard]] memory::memory_resource& scratch_resource() const noexcept;

private:
  friend struct detail::run_state;
  job_context(const std::atomic<bool>& cancelled, detail::node_execution& node) noexcept
      : cancelled_(cancelled), node_(node) {}
  const std::atomic<bool>& cancelled_;
  detail::node_execution& node_;
};
/** @brief 同步、无异常的 CPU 作业。 */
using job_function = core::unique_function<void(job_context&) noexcept>;
/** @brief 构建器内从零开始的节点编号。 */
using job_id = std::size_t;
/** @brief 拥有回调与静态拓扑的图。副本共享同一图，同一时刻只可运行一次。 */
class job_graph {
  friend class scheduler;
  friend class job_graph_builder;
  explicit job_graph(std::shared_ptr<detail::graph_data> data) : data_(std::move(data)) {}
  std::shared_ptr<detail::graph_data> data_;
};
/** @brief 登记节点和有向依赖，构建时检查环。 */
class CAORS_API job_graph_builder {
public:
  job_graph_builder() = default;
  job_graph_builder(job_graph_builder&&) noexcept = default;
  job_graph_builder& operator=(job_graph_builder&&) noexcept = default;
  job_graph_builder(const job_graph_builder&) = delete;
  job_graph_builder& operator=(const job_graph_builder&) = delete;
  /** @brief 接管一个 CPU 回调，返回图内编号。 */
  job_id add(job_function job);
  template <class F> job_id add(F&& f) { return add(job_function{std::forward<F>(f)}); }
  /** @brief 登记先后关系；重复边、自环及越界编号返回错误。 */
  [[nodiscard]] result<void, job_error> precede(job_id before, job_id after);
  /** @brief 校验无环后将拓扑与回调转入可复用的图。 */
  [[nodiscard]] result<job_graph, job_error> build() &&;

private:
  std::vector<job_function> jobs_;
  std::vector<std::vector<job_id>> edges_;
};
} // namespace caors::jobs

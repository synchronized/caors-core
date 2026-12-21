// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/execution/driver.h"
#include "caors/jobs/graph.h"

#include <chrono>
#include <memory>
#include <stop_token>

namespace caors::jobs {
namespace detail {
struct scheduler_state;
}
/** @brief 一次图执行的状态。失败和取消都须等待已经开始的节点退出。 */
enum class job_status { pending, running, succeeded, cancelled, failed };
/** @brief 提交前交给调度器的取消与清理通知。拒绝时只销毁回调，不发出通知。 */
struct job_lifetime {
  std::stop_token cancellation;
  caors::unique_function<void(job_status) noexcept> on_retired;
};
/** @brief 单次顶层运行可接纳的动态节点预算，空子图占一份席位。根图深度为零。 */
struct subgraph_limits {
  std::size_t max_live_nodes{};  ///< 尚未结束的子图占用的节点总数。
  std::size_t max_total_nodes{}; ///< 本次顶层运行累计接纳的动态节点数。
  std::size_t max_depth{};       ///< 根图深度为零，直接子图深度为一。
};
/** @brief 将静态图的一个局部域绑定到宿主执行器。执行器须活到相关投递排空。 */
struct job_domain_binding {
  job_domain_id domain;
  caors::executor_ref target;
};
/** @brief 调度器观察节点失败后，继续独立分支或协作取消整棵运行树。 */
enum class job_failure_policy { continue_independent, cancel_remaining };
/** @brief 单次节点回调的单调时钟读数。未请求依赖计时时 admitted 和 ready 等于 begin。 */
struct job_sample {
  job_id node;
  std::size_t depth;
  std::chrono::steady_clock::time_point admitted,ready,begin,end;
  bool failed;
  bool has_wait_times;
};
/** @brief 对实际执行的节点在调度锁外同步通知，可并发调用，不得阻塞或等待本图。 */
class job_observer {
public:
  virtual ~job_observer()=default;
  virtual void completed(const job_sample& sample) noexcept=0;
};

/** @brief 提交时显式设置动态工作预算，默认零预算，spawn_joined 返回 full。 */
struct job_run_options {
  subgraph_limits subgraphs{};
  std::span<const job_domain_binding> domains{};
  job_failure_policy failure_policy = job_failure_policy::continue_independent;
  /** @brief 可选观察器，运行工作区持有至退役，动态子图继承。空指针时不为观测读钟。 */
  std::shared_ptr<job_observer> observer{};
  /** @brief 额外预留每节点一个时刻，分离依赖等待和就绪后的排队时间。 */
  bool measure_waits{};
};
/** @brief 在调用线程同步执行指定图并返回终态。图已被占用时返回 busy，作业内调用返回 forbidden。 */
[[nodiscard]] CAORS_API result<job_status, job_error> execute_inline(const job_graph& graph);
/** @brief 在调用线程使用指定运行预算执行。 */
[[nodiscard]] CAORS_API result<job_status, job_error> execute_inline(const job_graph&,
                                                                     job_run_options);
template <class T>
[[nodiscard]] result<job_status, job_error> execute_inline(const job_graph_for<T>&,
                                                           run_binding<T>&&, job_run_options = {});
/** @brief 可复制的执行句柄；丢弃句柄不会取消图。 */
class CAORS_API job_run {
public:
  /** @brief 所有已开始的节点都已退出且图已进入终态时返回 true。 */
  bool ready() const noexcept;
  /** @brief 取得本次运行的状态快照。 */
  job_status status() const noexcept;
  /** @brief 请求跳过待执行节点，首次成功发出请求时返回 true。在途节点仍须自行退出。 */
  bool request_cancel() const noexcept;
  /** @brief 阻塞等待终态，不推进节点。单线程平台、作业内、执行器回调内或图有显式执行域时返回 forbidden。 */
  [[nodiscard]] result<job_status, job_error> wait() const;
  /** @brief 锁外调用一次；若已结束，在登记线程上立即调用。 */
  void on_complete(caors::unique_function<void(job_status) noexcept> callback) const;

private:
  friend class scheduler;
  explicit job_run(std::shared_ptr<detail::run_state> state) : state_(std::move(state)) {}
  std::shared_ptr<detail::run_state> state_;
};
/** @brief 选择由宿主直接推进节点的调度方式。 */
struct manual_drive_t {
  explicit constexpr manual_drive_t() = default;
};
/** @brief 构造无执行器的手动调度器。 */
inline constexpr manual_drive_t manual_drive{};

/** @brief 每轮节点预算、调度器持续席位总数及单次 Run 的自动并发上限。 */
struct job_driver_options {
  std::size_t batch_size = 32;
  std::size_t slots = 2;
  std::size_t max_pumps_per_run = 2;
};

/** @brief 管理静态图的接纳、推进与排空。 */
class CAORS_API scheduler {
public:
  /** @brief batch_size 限制每轮节点数，max_pumps 限制每个图同时排入执行器的轮数，均须为正。 */
  explicit scheduler(caors::executor_ref target, std::size_t batch_size = 32,
                     std::size_t max_pumps = 2);
  /** @brief 由宿主调用 pump 推进就绪节点；原生外部线程也可使用 help_until。 */
  explicit scheduler(manual_drive_t);
  /** @brief 一次预留全部持续席位，各次提交复用。预留失败归还此前取得的席位。 */
  [[nodiscard]] static result<std::unique_ptr<scheduler>, job_error>
  with_drivers(caors::driver_executor_ref target, job_driver_options options = {});
  scheduler(const scheduler&) = delete;
  scheduler& operator=(const scheduler&) = delete;
  ~scheduler();
  /** @brief 接纳图；只有自动模式需要预留续体许可。空图立即完成。 */
  [[nodiscard]] result<job_run, job_error> submit(const job_graph& graph);
  /** @brief 按本次运行的预算接纳图。 */
  [[nodiscard]] result<job_run, job_error> submit(const job_graph&, job_run_options);
  /** @brief 发布前绑定取消，工作区与终态前已登记的回调释放后在锁外通知一次。 */
  [[nodiscard]] result<job_run, job_error>
  submit_tracked(const job_graph& graph, job_lifetime lifetime, job_run_options options = {}) {
    std::shared_ptr<const void> empty;
    return submit_tracked_bound(graph, empty, options, std::move(lifetime));
  }
  /** @brief 带类型参数的受跟踪提交。接纳失败时保留参数。 */
  template <class T>
  [[nodiscard]] result<job_run, job_error>
  submit_tracked(const job_graph_for<T>& graph, run_binding<T>&& binding, job_lifetime lifetime,
                 job_run_options options = {}) {
    if (!binding)
      return unexpected{job_error::invalid};
    return submit_tracked_bound(graph.graph_, binding.value_, options, std::move(lifetime));
  }
  /** @brief 接纳带参数的图。接纳成功才转移 binding，类型必须与构图时一致。 */
  template <class T>
  [[nodiscard]] result<job_run, job_error>
  submit(const job_graph_for<T>& graph, run_binding<T>&& binding, job_run_options options = {}) {
    if (!binding)
      return unexpected{job_error::invalid};
    return submit_bound(graph.graph_, binding.value_, options);
  }
  /** @brief 关闭新接纳，已经提交的图继续运行。 */
  void close() noexcept;
  /** @brief 检查活动图和已排队的自动执行轮次是否都已清理。 */
  bool drained() const noexcept;
  /** @brief 调用线程最多执行 budget 个就绪节点，允许协助不同的图。作业内调用返回零。 */
  std::size_t pump(std::size_t budget) noexcept;
  /** @brief 只推进指定运行，返回本次实际执行的节点数，最多 budget 个。没有就绪节点时立即返回。
   *  @return 句柄无效或属于其他调度器时返回 invalid，作业内调用返回 forbidden。 */
  [[nodiscard]] result<std::size_t, job_error> pump(const job_run& run,
                                                    std::size_t budget) noexcept;
  /** @brief 协助执行各图，直至指定图结束。其他调度器的运行返回 invalid。
   * 单线程平台、作业内、执行器回调内或图有显式执行域时返回 forbidden。 */
  [[nodiscard]] result<job_status, job_error> help_until(const job_run& run);

private:
  friend CAORS_API result<job_status, job_error> execute_inline(const job_graph&, job_run_options);
  template <class T>
  friend result<job_status, job_error> execute_inline(const job_graph_for<T>&, run_binding<T>&&,
                                                      job_run_options);
  template <class T>
  static result<job_status, job_error>
  inline_typed(const job_graph_for<T>& graph, run_binding<T>& binding, job_run_options options) {
    if (!binding)
      return unexpected{job_error::invalid};
    return inline_bound(graph.graph_, binding.value_, options);
  }
  static result<job_status, job_error> inline_bound(const job_graph&, std::shared_ptr<const void>&,
                                                    job_run_options);
  result<job_run, job_error> submit_tracked_bound(const job_graph&, std::shared_ptr<const void>&,
                                                  job_run_options, job_lifetime);
  result<job_run, job_error> submit_bound(const job_graph&, std::shared_ptr<const void>&,
                                          job_run_options);
  std::shared_ptr<detail::scheduler_state> state_;
};
/** @brief 在当前线程用指定参数执行图，接纳失败时保留参数。 */
template <class T>
[[nodiscard]] result<job_status, job_error>
execute_inline(const job_graph_for<T>& graph, run_binding<T>&& binding, job_run_options options) {
  return scheduler::inline_typed(graph, binding, options);
}
} // namespace caors::jobs

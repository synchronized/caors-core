// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/result.h"
#include "caors/core/unique_function.h"
#include "caors/memory/memory_resource.h"
#include <atomic>
#include <memory>
#include <span>
#include <vector>

namespace caors::jobs {
class job_graph;
template <class T> class job_graph_builder_for;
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
/** @brief 图内执行域编号，零表示默认域。 */
struct job_domain_id {
  std::size_t index{};
  friend bool operator==(job_domain_id, job_domain_id) = default;
};
/** @brief Required 只允许在绑定入口执行，Preferred 允许宿主协助。 */
enum class job_affinity { required, preferred };
/** @brief 将子图的显式域映射到本次父图已有的域。 */
struct job_domain_mapping {
  job_domain_id child, parent;
};
/** @brief 单个节点在本次执行中的协作取消和失败入口，仅在调用期间有效。 */
class CAORS_API job_context {
public:
  /** @brief 查询本节点是否已标记失败，或整张图是否已请求取消。 */
  bool stop_requested() const noexcept;
  /** @brief 标记本节点失败。其依赖后继会跳过，独立分支可继续。 */
  void fail() noexcept;
  /** @brief 接纳本节点的结构化子图。回调与 Scratch 结束后才允许启动，父后继等待全部子图。 */
  [[nodiscard]] result<void, job_error>
  spawn_joined(const job_graph& graph, std::span<const job_domain_mapping> mapping = {}) noexcept;
  /** @brief 借用节点执行线程的临时资源。回调返回前须销毁临时对象，借用不得传给其他线程或后继。 */
  [[nodiscard]] memory::memory_resource& scratch_resource() const noexcept;

private:
  friend struct detail::run_state;
  template <class T> friend class job_graph_builder_for;
  const void* binding_address() const noexcept;
  job_context(const std::atomic<bool>& cancelled, detail::node_execution& node) noexcept
      : cancelled_(cancelled), node_(node) {}
  const std::atomic<bool>& cancelled_;
  detail::node_execution& node_;
};
/** @brief 同步、无异常的 CPU 作业。 */
using job_function = caors::unique_function<void(job_context&) noexcept>;
/** @brief 构建器内从零开始的节点编号。 */
using job_id = std::size_t;
/** @brief 拥有回调与静态拓扑的图。副本共享同一图，同一时刻只可运行一次。 */
class job_graph {
  friend class scheduler;
  friend class job_graph_builder;
  friend class job_context;
  explicit job_graph(std::shared_ptr<detail::graph_data> data) : data_(std::move(data)) {}
  std::shared_ptr<detail::graph_data> data_;
};

/** @brief 带运行参数的静态图。副本共享拓扑和同一执行权。 */
template <class T> class job_graph_for {
  friend class scheduler;
  friend class job_graph_builder_for<T>;
  explicit job_graph_for(job_graph graph) : graph_(std::move(graph)) {}
  job_graph graph_;
};
/** @brief 登记节点和有向依赖，构建时检查环。 */
class CAORS_API job_graph_builder {
public:
  job_graph_builder() : affinities_(0), domains_(0), jobs_(0), edges_(0) {}
  job_graph_builder(job_graph_builder&& other) : job_graph_builder() { *this = std::move(other); }
  job_graph_builder& operator=(job_graph_builder&&) noexcept = default;
  job_graph_builder(const job_graph_builder&) = delete;
  job_graph_builder& operator=(const job_graph_builder&) = delete;
  /** @brief 接管一个 CPU 回调，返回图内编号。 */
  job_id add(job_function job);
  template <class F> job_id add(F&& f) { return add(job_function{std::forward<F>(f)}); }
  /** @brief 登记图内执行域，在每次提交时绑定实际执行器。 */
  job_domain_id add_domain(job_affinity affinity);
  /** @brief 在指定局部域中登记节点，非法编号返回 invalid。 */
  [[nodiscard]] result<job_id, job_error> add(job_function job, job_domain_id domain);
  template <class F> [[nodiscard]] result<job_id, job_error> add(F&& fn, job_domain_id domain) {
    return add(job_function{std::forward<F>(fn)}, domain);
  }
  /** @brief 登记先后关系；重复边、自环及越界编号返回错误。 */
  [[nodiscard]] result<void, job_error> precede(job_id before, job_id after);
  /** @brief 将独立构建的节点和边整体追加，返回首节点编号。失败时保留双方已有拓扑。 */
  [[nodiscard]] result<job_id, job_error> append(job_graph_builder&& fragment);
  /** @brief 校验无环后将拓扑与回调转入可复用的图。 */
  [[nodiscard]] result<job_graph, job_error> build() &&;

private:
  std::vector<job_affinity> affinities_;
  std::vector<job_domain_id> domains_;
  std::vector<job_function> jobs_;
  std::vector<std::vector<job_id>> edges_;
};

/** @brief 构建接收只读 T 的节点。T 的引用成员或显式 reference_wrapper 由调用方同步。 */
template <class T> class job_graph_builder_for {
  static_assert(std::is_object_v<T> && std::same_as<T, std::remove_cv_t<T>>);

public:
  /** @brief 节点可借用本次运行的参数，引用只在回调期间有效。 */
  template <class F>
    requires std::is_nothrow_invocable_v<std::decay_t<F>&, job_context&, const T&>
  job_id add(F&& fn) {
    return builder_.add([fn = std::forward<F>(fn)](job_context& ctx) mutable noexcept {
      std::invoke(fn, ctx, *static_cast<const T*>(ctx.binding_address()));
    });
  }
  /** @brief 登记局部执行域。 */
  job_domain_id add_domain(job_affinity affinity) { return builder_.add_domain(affinity); }
  /** @brief 将带类型参数的节点登记到指定域。 */
  template <class F>
    requires std::is_nothrow_invocable_v<std::decay_t<F>&, job_context&, const T&>
  [[nodiscard]] result<job_id, job_error> add(F&& fn, job_domain_id domain) {
    return builder_.add(
        [fn = std::forward<F>(fn)](job_context& ctx) mutable noexcept {
          std::invoke(fn, ctx, *static_cast<const T*>(ctx.binding_address()));
        },
        domain);
  }
  /** @brief 登记节点之间的有向依赖。 */
  [[nodiscard]] result<void, job_error> precede(job_id before, job_id after) {
    return builder_.precede(before, after);
  }
  /** @brief 校验拓扑并移交回调。 */
  [[nodiscard]] result<job_graph_for<T>, job_error> build() && {
    auto graph = std::move(builder_).build();
    if (!graph)
      return unexpected{graph.error()};
    return job_graph_for<T>{std::move(*graph)};
  }

private:
  job_graph_builder builder_;
};

/** @brief 为一次提交准备的参数。成功接纳后转交 Run，失败时仍可重试。 */
template <class T> class run_binding {
  friend class scheduler;

public:
  run_binding(run_binding&&) noexcept = default;
  run_binding& operator=(run_binding&&) noexcept = default;
  /** @brief 直接构造拥有的 T，支持只移动类型。构造或分配异常在提交前传播。 */
  template <class... Args> static run_binding own(Args&&... args) {
    return run_binding{std::make_shared<const T>(std::forward<Args>(args)...)};
  }
  /** @brief 显式借用现有对象，调用方须保活至终态。 */
  static run_binding borrow(std::reference_wrapper<const T> value) noexcept {
    return run_binding{
        std::shared_ptr<const void>{std::shared_ptr<const void>{}, std::addressof(value.get())}};
  }
  /** @brief 是否仍持有可提交的参数。 */
  explicit operator bool() const noexcept { return static_cast<bool>(value_); }

private:
  explicit run_binding(std::shared_ptr<const void> value) noexcept : value_(std::move(value)) {}
  std::shared_ptr<const void> value_;
};
} // namespace caors::jobs

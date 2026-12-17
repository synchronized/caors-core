// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/profiling/profiling.h"
#include "caors/jobs/scheduler.h"
#include "caors/execution/current.h"
#include "caors/memory/arena_resource.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace caors::jobs {
namespace {
void dispatch(const std::shared_ptr<detail::run_state>& run) noexcept;
// MSVC 调试迭代器会在 vector 的 noexcept 移动构造内分配代理。
// 先准备所有空边表，再交换已有内容，任何分配失败都保留原拓扑。
void reserve_lists(std::vector<std::vector<job_id>>& lists, std::size_t needed) {
  if (needed <= lists.capacity())
    return;
  std::vector<std::vector<job_id>> replacement(0);
  const auto capacity = lists.capacity();
  const auto growth = (std::min)(capacity, lists.max_size() - capacity);
  replacement.reserve((std::max)(needed, capacity + growth));
  for (std::size_t i = 0; i < lists.size(); ++i)
    replacement.emplace_back(std::size_t{0});
  for (std::size_t i = 0; i < lists.size(); ++i)
    replacement[i].swap(lists[i]);
  replacement.swap(lists);
}
bool terminal(job_status s) noexcept {
  return s == job_status::succeeded || s == job_status::cancelled || s == job_status::failed;
}
thread_local bool executing_job{};
struct job_guard {
  bool previous = std::exchange(executing_job, true);
  ~job_guard() { executing_job = previous; }
};
bool may_block() noexcept {
  return config::has_background_threads && !executing_job && !caors::current_executor();
}
}
namespace detail {
struct joined_group {
  std::shared_ptr<run_state> parent;
  std::shared_ptr<run_state> first;
  job_id node{};
  std::size_t remaining{};
  bool failed{};
};
struct node_execution {
  run_state* run{};
  job_id id{};
  std::shared_ptr<joined_group> children;
  const void* binding{};
  std::atomic<bool> failed{};
  std::optional<caors::arena_scope> scratch;
};
struct graph_data {
  graph_data() : affinities(0), domains(0), jobs(0), edges(0), indegrees(0), levels(0) {}
  std::vector<job_affinity> affinities;
  std::vector<job_domain_id> domains;
  std::vector<job_function> jobs;
  std::vector<std::vector<job_id>> edges;
  std::vector<std::size_t> indegrees;
  std::vector<std::vector<job_id>> levels;
  std::atomic<bool> busy{};
};
struct execution_route {
  std::optional<caors::executor_ref> target;
  bool required{};
};
struct domain_routes {
  explicit domain_routes(std::size_t count, std::size_t nodes)
      : domains(count + 1), permits(nodes) {}
  std::vector<execution_route> domains;
  std::vector<caors::continuation_permit> permits;
  std::size_t next_post{}, assist_ready{};
};
struct scheduler_state {
  struct executor_drive {
    caors::executor_ref target;
    std::size_t budget, max_pumps;
  };
  scheduler_state() = default;
  scheduler_state(caors::executor_ref executor, std::size_t size, std::size_t width)
      : automatic(executor_drive{executor, size, width}) {}
  struct shared_drive {
    explicit shared_drive(job_driver_options opts)
        : options(opts), slots(0), active(opts.slots, false) {
      slots.reserve(opts.slots);
    }
    job_driver_options options;
    std::vector<caors::driver_slot> slots;
    std::vector<bool> active;
  };
  std::unique_ptr<shared_drive> shared;
  const std::optional<executor_drive> automatic;
  std::mutex mutex;
  std::condition_variable changed;
  std::vector<std::shared_ptr<run_state>> runs;
  std::size_t cursor{}, deliveries{};
  bool inline_only{};
  bool closed{};
  void release_idle_drivers(std::unique_lock<std::mutex>& lock) noexcept {
    if (!closed || !runs.empty() || deliveries || !shared)
      return;
    auto retired = std::move(shared);
    ++deliveries;
    lock.unlock();
    retired.reset();
    lock.lock();
    --deliveries;
    changed.notify_all();
  }
};
struct run_state : std::enable_shared_from_this<run_state> {
  struct batch_cursor {
    std::size_t pos{}, end{};
  };

  struct executor_batches {
    struct batch {
      std::size_t waiting{};
      std::size_t available{};
      std::size_t begin{}, end{};
    };
    executor_batches(const graph_data& graph, const scheduler_state::executor_drive& drive)
        : batch_of(graph.jobs.size()), members(0), batches(0), posted(0), permits(0) {
      posted.reserve(graph.jobs.size());
      for (const auto& level : graph.levels) {
        const auto size = (std::min)(drive.budget, 1 + (level.size() - 1) / drive.max_pumps);
        for (std::size_t i = 0; i < level.size(); ++i) {
          if (i % size == 0) {
            batches.emplace_back();
            batches.back().begin = members.size();
          }
          members.push_back(level[i]);
          batches.back().end = members.size();
          batch_of[level[i]] = batches.size() - 1;
          ++batches.back().waiting;
        }
      }
    }
    std::vector<std::size_t> batch_of;
    std::vector<job_id> members;
    std::vector<batch> batches;
    std::vector<std::size_t> posted;
    std::vector<caors::continuation_permit> permits;
    std::size_t next_batch{};

    void resolve_member(job_id id, bool ready) noexcept {
      const auto index = batch_of[id];
      auto& b = batches[index];
      if (ready)
        ++b.available;
      if (--b.waiting == 0 && b.available)
        posted.push_back(index);
    }
  };

  struct run_workspace {
    run_workspace(std::shared_ptr<graph_data> data,
                  const std::optional<scheduler_state::executor_drive>& drive,
                  std::unique_ptr<domain_routes> route_table)
        : graph(std::move(data)), indegrees(graph->indegrees), taken(indegrees.size()),
          resolved_nodes(0), routes(std::move(route_table)), remaining(indegrees.size()) {
      // 接纳阶段的空向量也使用长度构造，使 MSVC Debug 迭代器代理的分配失败可展开。
      resolved_nodes.reserve(remaining);
      if (drive && !routes)
        automatic.emplace(*graph, *drive);
      for (job_id id = 0; id < indegrees.size(); ++id)
        if (!indegrees[id])
          make_ready(id);
    }
    std::shared_ptr<graph_data> graph;
    std::shared_ptr<const void> binding;
    std::vector<std::size_t> indegrees;
    std::vector<bool> taken;
    std::vector<job_id> resolved_nodes;
    std::optional<executor_batches> automatic;
    std::unique_ptr<domain_routes> routes;
    std::size_t next_node{}, ready_count{}, remaining{}, running{};
    bool any_failed{};
    using clock = std::chrono::steady_clock;
    std::shared_ptr<job_observer> observer;
    std::unique_ptr<clock::time_point[]> ready_times;
    clock::time_point admitted{};

    void prepare_samples(const std::shared_ptr<job_observer>& target, bool waits) {
      observer = target;
      if (observer && waits && remaining)
        ready_times = std::make_unique<clock::time_point[]>(remaining);
    }
    void open_samples() noexcept {
      if (ready_times)
        admitted = clock::now();
    }

    const execution_route& route(job_id id) const noexcept {
      return routes->domains[graph->domains.empty() ? 0 : graph->domains[id].index];
    }
    void make_ready(job_id id) noexcept {
      if (ready_times)
        ready_times[id] = clock::now();
      if (routes && !route(id).required)
        ++routes->assist_ready;
      resolved_nodes.push_back(id);
      ++ready_count;
      if (automatic)
        automatic->resolve_member(id, true);
    }
    job_id claim(batch_cursor* preferred) noexcept {
      job_id id;
      if (preferred) {
        while (preferred->pos < preferred->end && taken[automatic->members[preferred->pos]])
          ++preferred->pos;
      }
      if (preferred && preferred->pos < preferred->end) {
        id = automatic->members[preferred->pos++];
      } else {
        while (taken[resolved_nodes[next_node]] ||
               (routes && route(resolved_nodes[next_node]).required))
          ++next_node;
        id = resolved_nodes[next_node++];
      }
      take(id);
      return id;
    }
    void take(job_id id) noexcept {
      if (routes && !route(id).required)
        --routes->assist_ready;
      taken[id] = true;
      --ready_count;
      if (automatic)
        --automatic->batches[automatic->batch_of[id]].available;
      ++running;
    }
    void skip_dependents(job_id failed) noexcept {
      // 每个节点仅在可运行或确定跳过时入列一次。用新增的尾部逐层传播失败，无需递归或额外分配。
      const auto first_skipped = resolved_nodes.size();
      auto skip_children = [&](job_id parent) {
        for (auto child : graph->edges[parent]) {
          if (taken[child])
            continue;
          taken[child] = true;
          --remaining;
          if (automatic)
            automatic->resolve_member(child, false);
          resolved_nodes.push_back(child);
        }
      };
      skip_children(failed);
      for (auto i = first_skipped; i < resolved_nodes.size(); ++i)
        skip_children(resolved_nodes[i]);
    }
    void resolve(job_id id, bool failed, bool cancelled) noexcept {
      --running;
      --remaining;
      any_failed |= failed;
      if (cancelled)
        return;
      if (failed) {
        skip_dependents(id);
      } else {
        for (auto successor : graph->edges[id])
          if (!taken[successor] && !--indegrees[successor])
            make_ready(successor);
      }
    }
  };

  struct completion_node {
    using callback = caors::unique_function<void(job_status) noexcept>;
    explicit completion_node(callback&& cb) noexcept : notify(std::move(cb)) {}
    callback notify;
    std::unique_ptr<completion_node> next;
  };

  run_state(std::shared_ptr<scheduler_state> scheduler, std::shared_ptr<graph_data> graph,
            std::unique_ptr<domain_routes> routes)
      : owner(std::move(scheduler)), work(std::make_unique<run_workspace>(
                                         std::move(graph), owner->automatic, std::move(routes))) {}
  std::shared_ptr<scheduler_state> owner;
  std::unique_ptr<run_workspace> work;
  struct lifetime_state {
    using cancel_fn = caors::unique_function<void() noexcept>;
    completion_node::callback retired;
    std::stop_callback<cancel_fn> cancel;
    lifetime_state(job_lifetime&& hooks, cancel_fn fn)
        : retired(std::move(hooks.on_retired)), cancel(hooks.cancellation, std::move(fn)) {}
  };
  std::unique_ptr<lifetime_state> lifetime;
  std::unique_ptr<completion_node> callbacks;
  completion_node* last_callback{};
  run_state* root = this;
  std::shared_ptr<run_state> root_owner;
  job_run_options options;
  std::size_t live_nodes{}, total_nodes{}, depth{}, charge{};
  std::shared_ptr<joined_group> joined;
  std::shared_ptr<run_state> sibling;
  bool held{}, multi_domain{};
  std::size_t active_pumps{};
  job_status status{job_status::pending};
  std::atomic<bool> cancel_requested{};

  bool available() const noexcept {
    return work && !held && !cancel_requested &&
           (work->routes ? work->routes->assist_ready : work->ready_count);
  }

  // 调用方持调度锁。成功认领后 running 保证工作区一直存活到 resolve。
  std::optional<job_id> claim(batch_cursor* preferred = nullptr) noexcept {
    if (!available())
      return {};
    status = job_status::running;
    return work->claim(preferred);
  }

  // 总是从根运行发出。清理未开始的子图可能临时解锁，调用者持有根或仍在运行的节点。
  bool cancel_tree(std::unique_lock<std::mutex>& lock) noexcept {
    if (terminal(status) || cancel_requested.exchange(true))
      return false;
    for (auto& r : owner->runs)
      if (r->root == this)
        r->cancel_requested = true;
    for (;;) {
      std::shared_ptr<detail::run_state> ready;
      for (auto& r : owner->runs)
        if (r->root == this && r->work && !r->held && !r->work->running) {
          ready = r;
          break;
        }
      if (!ready)
        break;
      ready->finish_if_ready(std::move(lock));
      lock = std::unique_lock{owner->mutex};
    }
    return true;
  }

  void execute(job_id id) noexcept {
    bool failed;
    std::shared_ptr<joined_group> children;
    {
      job_guard guard;
      node_execution node;
      node.run = this;
      node.id = id;
      node.binding = work->binding.get();
      job_context ctx{cancel_requested, node};
      using clock = run_workspace::clock;
      const auto begin = work->observer ? clock::now() : clock::time_point{};
      {
        CAORS_PROFILE_DETAIL_SCOPE("jobs.node");
        work->graph->jobs[id](ctx);
      }
      failed = node.failed;
      if (work->observer) {
        const auto end = clock::now();
        const bool waits = bool(work->ready_times);
        const auto admitted = waits ? work->admitted : begin;
        // 无前驱节点在工作区开放时即就绪，子图准备期不计作依赖等待。
        const auto ready = waits && work->graph->indegrees[id] ? work->ready_times[id] : admitted;
        work->observer->completed({id, depth, admitted, ready, begin, end, failed, waits});
      }
      children = std::move(node.children);
    }
    std::unique_lock lock{owner->mutex};
    // 以调度锁下观察失败为界，先封住领取，再发布子图或结算当前节点。
    if (failed && root->options.failure_policy == job_failure_policy::cancel_remaining)
      root->cancel_tree(lock);
    if (children && children->remaining) {
      children->failed = failed;
      // Scratch 已回收；逐个开放接纳的子图。每个未开放的子图都占用剩余计数。
      auto child = std::move(children->first);
      while (child) {
        auto next = std::move(child->sibling);
        child->work->open_samples();
        child->held = false;
        if (failed || cancel_requested)
          child->cancel_requested = true;
        child->finish_if_ready(std::move(lock));
        dispatch(child);
        child = std::move(next);
        lock = std::unique_lock{owner->mutex};
      }
      return;
    }
    work->resolve(id, failed, cancel_requested);
    owner->changed.notify_all();
    finish_if_ready(std::move(lock));
  }

  void finish_if_ready(std::unique_lock<std::mutex> lock) noexcept {
    std::shared_ptr<run_state> parent;
    auto* current = this;
    while (auto next = current->finish_one(lock)) {
      parent = std::move(next);
      current = parent.get();
    }
    if (parent) {
      lock.unlock();
      dispatch(parent);
    }
  }

  // 沿父链逐层交付完成，不消耗与用户配置的嵌套深度成正比的调用栈。
  std::shared_ptr<run_state> finish_one(std::unique_lock<std::mutex>& lock) noexcept {
    if (held || !work || work->running || (work->remaining && !cancel_requested))
      return {};
    const auto final = work->any_failed   ? job_status::failed
                       : cancel_requested ? job_status::cancelled
                                          : job_status::succeeded;
    auto retired = std::move(work);
    auto notify = std::move(callbacks);
    last_callback = nullptr;
    retired->graph->busy.store(false);
    status = final;
    owner->changed.notify_all();
    lock.unlock();

    // 析构图捕获、归还未消费的许可、交付回调都允许重入查询。
    retired.reset();
    {
      job_guard guard;
      for (auto* node = notify.get(); node; node = node->next.get())
        node->notify(final);
    }
    // 保留全部回调直到交付结束，再逐个销毁，避免长链递归析构。
    while (notify) {
      auto node = std::move(notify);
      notify = std::move(node->next);
    }
    if (lifetime) {
      auto done = std::move(lifetime->retired);
      // 注销可能等待另一个线程的取消回调，不能持有调度锁。
      lifetime.reset();
      job_guard guard;
      if (done)
        done(final);
    }
    lock.lock();
    std::erase_if(owner->runs, [this](const auto& run) { return run.get() == this; });
    owner->changed.notify_all();
    auto group = std::move(joined);
    if (group) {
      root->live_nodes -= charge;
      group->failed |= final == job_status::failed;
      if (!--group->remaining) {
        auto& parent = *group->parent;
        parent.work->resolve(group->node, group->failed, parent.cancel_requested);
        return std::move(group->parent);
      }
    }
    owner->release_idle_drivers(lock);
    return {};
  }
};
} // namespace detail

namespace {
using detail::run_state;
// 调度锁只保护选择和计数；driver 的 request_schedule 只排队，回调由执行器锁外运行。
void wake_shared_locked(detail::scheduler_state& s) noexcept {
  auto& drive = *s.shared;
  std::size_t demand{};
  for (auto& r : s.runs) {
    if (r->available())
      demand +=
          (std::min)({r->work->ready_count, drive.options.max_pumps_per_run - r->root->active_pumps,
                      drive.slots.size() - demand});
  }
  for (std::size_t i = 0; i < drive.slots.size() && demand; ++i) {
    if (drive.active[i])
      continue;
    drive.active[i] = true;
    ++s.deliveries;
    if (!drive.slots[i].request_schedule())
      CAORS_FATAL("jobs driver released while active");
    --demand;
  }
}
caors::driver_action shared_turn(detail::scheduler_state& s, std::size_t index) noexcept {
  std::unique_lock lock{s.mutex};
  auto& drive = *s.shared;
  for (std::size_t n = 0; n < drive.options.batch_size; ++n) {
    std::shared_ptr<run_state> run;
    std::optional<job_id> id;
    for (std::size_t i = 0; i < s.runs.size(); ++i) {
      s.cursor %= s.runs.size();
      auto& candidate = s.runs[s.cursor++];
      if (candidate->root->active_pumps < drive.options.max_pumps_per_run &&
          (id = candidate->claim())) {
        run = candidate;
        ++run->root->active_pumps;
        break;
      }
    }
    if (!run)
      break;
    lock.unlock();
    run->execute(*id);
    lock.lock();
    --run->root->active_pumps;
    wake_shared_locked(s);
    lock.unlock();
    run.reset();
    lock.lock();
  }
  for (auto& r : s.runs)
    if (r->available() && r->root->active_pumps < drive.options.max_pumps_per_run)
      return caors::driver_action::again;
  drive.active[index] = false;
  --s.deliveries;
  s.changed.notify_all();
  s.release_idle_drivers(lock);
  return caors::driver_action::idle;
}
void dispatch_domains(const std::shared_ptr<run_state>& run) noexcept {
  auto& s = *run->owner;
  for (;;) {
    caors::continuation_permit permit;
    job_id id{};
    {
      std::lock_guard lock{s.mutex};
      if (!run->work || run->held || run->cancel_requested || !run->work->routes)
        return;
      auto& w = *run->work;
      auto& routes = *w.routes;
      if (routes.next_post >= w.resolved_nodes.size())
        return;
      id = w.resolved_nodes[routes.next_post++];
      if (w.taken[id] || !w.route(id).target)
        continue;
      permit = std::move(routes.permits[id]);
      ++s.deliveries;
    }
    caors::work_item turn{[run, id]() noexcept {
      auto& s = *run->owner;
      std::unique_lock lock{s.mutex};
      if (run->work && !run->cancel_requested && !run->work->taken[id]) {
        run->status = job_status::running;
        run->work->take(id);
        lock.unlock();
        run->execute(id);
        dispatch(run);
        lock.lock();
      }
      --s.deliveries;
      s.changed.notify_all();
      s.release_idle_drivers(lock);
    }};
    if (!permit.try_post(std::move(turn)))
      CAORS_FATAL("invalid domain permit");
  }
}
// 每组完全就绪的节点提供一次有预算的驱动机会。普通队列满或关闭后仍可兑现。
void dispatch(const std::shared_ptr<run_state>& requested) noexcept {
  auto& s = *requested->owner;
  if (requested->multi_domain)
    dispatch_domains(requested);
  if (!s.automatic) {
    std::lock_guard lock{s.mutex};
    if (s.shared)
      wake_shared_locked(s);
    return;
  }
  for (;;) {
    auto run = requested;
    caors::continuation_permit permit;
    run_state::batch_cursor cursor;
    {
      std::lock_guard lock{s.mutex};
      if (requested->root->active_pumps >= s.automatic->max_pumps)
        return;
      auto pending = [](const auto& r) {
        return r->work && r->work->automatic && !r->held && !r->cancel_requested &&
               r->work->automatic->next_batch < r->work->automatic->posted.size();
      };
      if (!pending(run)) {
        if (!requested->root->total_nodes)
          return;
        auto other = std::find_if(s.runs.begin(), s.runs.end(), [&](const auto& r) {
          return r->root == requested->root && pending(r);
        });
        if (other == s.runs.end())
          return;
        run = *other;
      }
      auto& work = *run->work->automatic;
      if (work.next_batch == work.posted.size())
        return;
      const auto index = work.posted[work.next_batch++];
      const auto& batch = work.batches[index];
      if (!batch.available)
        continue;
      cursor = {batch.begin, batch.end};
      permit = std::move(work.permits[index]);
      ++s.deliveries;
      ++run->root->active_pumps;
    }
    caors::work_item pump{[run, cursor]() mutable noexcept {
      auto& s = *run->owner;
      {
        CAORS_PROFILE_SCOPE("jobs.pump");
        for (std::size_t i = 0; i < s.automatic->budget; ++i) {
          std::optional<job_id> id;
          {
            std::lock_guard lock{s.mutex};
            id = run->claim(&cursor);
          }
          if (!id)
            break;
          run->execute(*id);
        }
      }
      {
        std::lock_guard lock{s.mutex};
        --run->root->active_pumps;
      }
      dispatch(run);
      std::lock_guard lock{s.mutex};
      --s.deliveries;
      s.changed.notify_all();
    }};
    if (!permit.try_post(std::move(pump)))
      CAORS_FATAL("invalid jobs pump permit");
  }
}
} // namespace

namespace {
job_error from_submit_error(caors::submit_error error) noexcept {
  switch (error) {
  case caors::submit_error::invalid:
    return job_error::invalid;
  case caors::submit_error::closed:
    return job_error::closed;
  case caors::submit_error::full:
    return job_error::full;
  case caors::submit_error::out_of_memory:
    return job_error::out_of_memory;
  }
  return job_error::invalid;
}
result<std::shared_ptr<detail::run_state>, job_error>
prepare_run(const std::shared_ptr<detail::scheduler_state>& owner,
            const std::shared_ptr<detail::graph_data>& data,
            std::unique_ptr<detail::domain_routes> routes) {
  auto& s = *owner;
  if (routes) {
    for (job_id i = 0; i < data->jobs.size(); ++i) {
      const auto index = data->domains.empty() ? 0 : data->domains[i].index;
      auto& route = routes->domains[index];
      if (route.target) {
        auto permit = route.target->reserve_continuation();
        if (!permit)
          return unexpected{from_submit_error(permit.error())};
        routes->permits[i] = std::move(*permit);
      }
    }
  }
  auto run = std::make_shared<detail::run_state>(owner, data, std::move(routes));
  run->multi_domain = static_cast<bool>(run->work->routes);
  if (auto& schedule = run->work->automatic; schedule) {
    schedule->permits.reserve(schedule->batches.size());
    for (std::size_t i = 0; i < schedule->batches.size(); ++i) {
      auto permit = s.automatic->target.reserve_continuation();
      if (!permit) {
        if (permit.error() == caors::submit_error::out_of_memory)
          return unexpected{job_error::out_of_memory};
        return unexpected{permit.error() == caors::submit_error::closed ? job_error::closed
                                                                            : job_error::full};
      }
      schedule->permits.push_back(std::move(*permit));
    }
  }
  return run;
}
}
result<void, job_error>
job_context::spawn_joined(const job_graph& graph,
                          std::span<const job_domain_mapping> mapping) noexcept {
  auto& parent = *node_.run;
  auto& root = *parent.root;
  const auto data = graph.data_;
  if (!data)
    return unexpected{job_error::invalid};
  const auto charge = (std::max)(std::size_t{1}, data->jobs.size());
  const auto limits = root.options.subgraphs;
  auto check = [&]() -> result<void, job_error> {
    if (parent.cancel_requested || node_.failed)
      return unexpected{job_error::closed};
    if (parent.depth >= limits.max_depth || charge > limits.max_live_nodes - root.live_nodes ||
        charge > limits.max_total_nodes - root.total_nodes)
      return unexpected{job_error::full};
    if (data->busy)
      return unexpected{job_error::busy};
    return {};
  };
  {
    std::lock_guard lock{parent.owner->mutex};
    auto allowed = check();
    if (!allowed)
      return allowed;
  }
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    std::unique_ptr<detail::domain_routes> routes;
    if (mapping.size() != data->affinities.size())
      return unexpected{job_error::invalid};
    if (parent.multi_domain || !mapping.empty()) {
      if (!parent.multi_domain)
        return unexpected{job_error::invalid};
      routes = std::make_unique<detail::domain_routes>(mapping.size(), data->jobs.size());
      routes->domains[0] = parent.work->route(node_.id);
      std::vector<bool> mapped(mapping.size() + 1);
      for (auto [child, source] : mapping) {
        if (!child.index || child.index > mapping.size() || mapped[child.index] ||
            source.index >= parent.work->routes->domains.size())
          return unexpected{job_error::invalid};
        mapped[child.index] = true;
        auto& route = routes->domains[child.index];
        route = parent.work->routes->domains[source.index];
        route.required |= data->affinities[child.index - 1] == job_affinity::required;
        if (route.required && (!route.target || parent.owner->inline_only))
          return unexpected{job_error::forbidden};
      }
    }
    auto prepared = prepare_run(parent.owner, data, std::move(routes));
    if (!prepared)
      return unexpected{prepared.error()};
    auto child = std::move(*prepared);
    child->work->prepare_samples(parent.work->observer, bool(parent.work->ready_times));
    if (!node_.children) {
      auto group = std::make_shared<detail::joined_group>();
      group->parent = parent.shared_from_this();
      group->node = node_.id;
      node_.children = std::move(group);
    }
    std::lock_guard lock{parent.owner->mutex};
    auto allowed = check();
    if (!allowed)
      return allowed;
    parent.owner->runs.push_back(child);
    if (data->busy.exchange(true)) {
      parent.owner->runs.pop_back();
      return unexpected{job_error::busy};
    }
    child->root = &root;
    child->root_owner = root.shared_from_this();
    child->depth = parent.depth + 1;
    child->held = true;
    child->joined = node_.children;
    child->charge = charge;
    root.live_nodes += charge;
    root.total_nodes += charge;
    ++node_.children->remaining;
    child->sibling = std::exchange(node_.children->first, child);
    return {};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{job_error::out_of_memory};
  } catch (const std::length_error&) {
    return unexpected{job_error::full};
  }
#endif
}
job_id job_graph_builder::add(job_function job) {
  const auto id = jobs_.size();
  if (!affinities_.empty())
    domains_.resize(id + 1);
  reserve_lists(edges_, id + 1);
  edges_.emplace_back(std::size_t{0});
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    jobs_.push_back(std::move(job));
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    edges_.pop_back();
    throw;
  }
#endif
  return id;
}
job_domain_id job_graph_builder::add_domain(job_affinity affinity) {
  if (affinities_.empty())
    domains_.resize(jobs_.size());
  affinities_.push_back(affinity);
  return {affinities_.size()};
}
result<job_id, job_error> job_graph_builder::add(job_function fn, job_domain_id domain) {
  if (domain.index > affinities_.size())
    return unexpected{job_error::invalid};
  const auto id = add(std::move(fn));
  if (domain.index)
    domains_[id] = domain;
  return id;
}
result<void, job_error> job_graph_builder::precede(job_id before, job_id after) {
  if (before >= jobs_.size() || after >= jobs_.size() || before == after)
    return unexpected{job_error::invalid};
  auto& edges = edges_[before];
  if (std::find(edges.begin(), edges.end(), after) != edges.end())
    return unexpected{job_error::duplicate_edge};
  edges.push_back(after);
  return {};
}
result<job_id, job_error> job_graph_builder::append(job_graph_builder&& fragment) {
  const auto offset = jobs_.size();
  const auto count = fragment.jobs_.size();
  if (this == &fragment || count == 0 || count > jobs_.max_size() - offset ||
      count > edges_.max_size() - offset)
    return unexpected{job_error::invalid};
  // 两次扩容完成后仅交换边表和移动无异常回调，不发布半个片段。
  if (fragment.affinities_.size() > affinities_.max_size() - affinities_.size())
    return unexpected{job_error::invalid};
  const auto domain_base = affinities_.size();
  affinities_.reserve(domain_base + fragment.affinities_.size());
  if (domain_base || !fragment.affinities_.empty())
    domains_.resize(offset + count);
  jobs_.reserve(offset + count);
  reserve_lists(edges_, offset + count);
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    while (edges_.size() < offset + count)
      edges_.emplace_back(std::size_t{0});
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    while (edges_.size() > offset)
      edges_.pop_back();
    throw;
  }
#endif
  affinities_.insert(affinities_.end(), fragment.affinities_.begin(), fragment.affinities_.end());
  for (job_id i = 0; i < count; ++i) {
    if (!fragment.affinities_.empty() && fragment.domains_[i].index)
      domains_[offset + i] = {domain_base + fragment.domains_[i].index};
    for (auto& successor : fragment.edges_[i])
      successor += offset;
    edges_[offset + i].swap(fragment.edges_[i]);
    jobs_.push_back(std::move(fragment.jobs_[i]));
  }
  fragment.domains_.clear();
  fragment.affinities_.clear();
  fragment.edges_.clear();
  fragment.jobs_.clear();
  return offset;
}
result<job_graph, job_error> job_graph_builder::build() && {
  for (auto affinity : affinities_)
    if (affinity != job_affinity::required && affinity != job_affinity::preferred)
      return unexpected{job_error::invalid};
  auto data = std::make_shared<detail::graph_data>();
  data->indegrees.resize(jobs_.size());
  for (job_id i = 0; i < jobs_.size(); ++i) {
    if (!jobs_[i])
      return unexpected{job_error::invalid};
    for (auto to : edges_[i])
      ++data->indegrees[to];
  }
  auto counts = data->indegrees;
  std::vector<job_id> level(0);
  for (job_id i = 0; i < counts.size(); ++i)
    if (!counts[i])
      level.push_back(i);
  std::size_t visited{};
  while (!level.empty()) {
    visited += level.size();
    std::vector<job_id> next(0);
    for (auto id : level)
      for (auto to : edges_[id])
        if (!--counts[to])
          next.push_back(to);
    reserve_lists(data->levels, data->levels.size() + 1);
    data->levels.emplace_back(std::size_t{0}).swap(level);
    level.swap(next);
  }
  if (visited != jobs_.size())
    return unexpected{job_error::cycle};
  domains_.resize(affinities_.empty() ? 0 : jobs_.size());
  data->domains = std::move(domains_);
  data->affinities = std::move(affinities_);
  data->jobs = std::move(jobs_);
  data->edges = std::move(edges_);
  return job_graph{std::move(data)};
}
bool job_context::stop_requested() const noexcept { return node_.failed || cancelled_; }
const void* job_context::binding_address() const noexcept { return node_.binding; }
void job_context::fail() noexcept { node_.failed = true; }
caors::memory_resource& job_context::scratch_resource() const noexcept {
  if (!node_.scratch) {
    // 与宿主的 thread_scratch 分开，协助执行或嵌套轮询时只回滚本节点的临时分配。
    thread_local caors::arena_resource arena;
    node_.scratch.emplace(arena);
  }
  return *node_.scratch->resource();
}
job_status job_run::status() const noexcept {
  std::lock_guard lock{state_->owner->mutex};
  return state_->status;
}
bool job_run::ready() const noexcept { return terminal(status()); }
bool job_run::request_cancel() const noexcept {
  auto run = state_;
  std::unique_lock lock{run->owner->mutex};
  return run->cancel_tree(lock);
}
result<job_status, job_error> job_run::wait() const {
  if (!may_block() || state_->multi_domain)
    return unexpected{job_error::forbidden};
  auto& s = *state_->owner;
  std::unique_lock lock{s.mutex};
  s.changed.wait(lock, [&] { return terminal(state_->status); });
  return state_->status;
}
void job_run::on_complete(caors::unique_function<void(job_status) noexcept> cb) const {
  if (!cb)
    return;
  auto run = state_;
  std::unique_lock lock{run->owner->mutex};
  auto final = run->status;
  lock.unlock();
  if (terminal(final)) {
    cb(final);
    return;
  }
  // 小回调的移动也会执行用户析构。先在锁外构造节点，入列时只转移指针。
  auto node = std::make_unique<detail::run_state::completion_node>(std::move(cb));
  lock.lock();
  final = run->status;
  if (!terminal(final)) {
    auto& next = run->last_callback ? run->last_callback->next : run->callbacks;
    run->last_callback = node.get();
    next = std::move(node);
    return;
  }
  lock.unlock();
  node->notify(final);
}
scheduler::scheduler(caors::executor_ref target, std::size_t budget, std::size_t width)
    : state_(std::make_shared<detail::scheduler_state>(target, budget, width)) {
  if (!budget || !width) {
#if CAORS_HAS_EXCEPTIONS
    throw std::invalid_argument{"jobs batch size and pump count must be positive"};
#else
    CAORS_FATAL("jobs batch size and pump count must be positive");
#endif
  }
}
scheduler::scheduler(manual_drive_t) : state_(std::make_shared<detail::scheduler_state>()) {}
result<std::unique_ptr<scheduler>, job_error>
scheduler::with_drivers(caors::driver_executor_ref target, job_driver_options opts) {
  if (!opts.batch_size || !opts.slots || !opts.max_pumps_per_run)
    return unexpected{job_error::invalid};
  auto instance = std::make_unique<scheduler>(manual_drive);
  auto drive = std::make_unique<detail::scheduler_state::shared_drive>(opts);
  std::weak_ptr<detail::scheduler_state> owner = instance->state_;
  for (std::size_t i = 0; i < opts.slots; ++i) {
    caors::driver_callback cb{[owner, i]() noexcept {
      if (auto s = owner.lock())
        return shared_turn(*s, i);
      return caors::driver_action::stop;
    }};
    auto slot = target.reserve_driver(std::move(cb));
    if (!slot) {
      switch (slot.error()) {
      case caors::submit_error::closed:
        return unexpected{job_error::closed};
      case caors::submit_error::full:
        return unexpected{job_error::full};
      case caors::submit_error::out_of_memory:
        return unexpected{job_error::out_of_memory};
      default:
        return unexpected{job_error::invalid};
      }
    }
    drive->slots.push_back(std::move(*slot));
  }
  instance->state_->shared = std::move(drive);
  return instance;
}
scheduler::~scheduler() {
  close();
  if (!drained())
    CAORS_FATAL("jobs scheduler destroyed before drain");
}
result<job_run, job_error> scheduler::submit(const job_graph& graph) {
  std::shared_ptr<const void> empty;
  return submit_bound(graph, empty, {});
}
result<job_run, job_error> scheduler::submit(const job_graph& graph, job_run_options options) {
  std::shared_ptr<const void> empty;
  return submit_bound(graph, empty, options);
}
result<job_run, job_error> scheduler::submit_bound(const job_graph& graph,
                                                   std::shared_ptr<const void>& binding,
                                                   job_run_options options) {
  return submit_tracked_bound(graph, binding, options, {});
}
result<job_run, job_error> scheduler::submit_tracked_bound(const job_graph& graph,
                                                           std::shared_ptr<const void>& binding,
                                                           job_run_options options,
                                                           job_lifetime lifetime) {
  auto& s = *state_;
  // 预留许可会调用宿主执行器。即使它替换了传入的句柄，接纳和释放也必须针对同一张图。
  const auto data = graph.data_;
  const auto* original_address = binding.get();
  const std::weak_ptr<const void> original_binding = binding;
  if (!data || (options.failure_policy != job_failure_policy::continue_independent &&
                options.failure_policy != job_failure_policy::cancel_remaining))
    return unexpected{job_error::invalid};
  {
    std::lock_guard lock{s.mutex};
    if (s.closed)
      return unexpected{job_error::closed};
    if (data->busy)
      return unexpected{job_error::busy};
  }
  const auto count = data->affinities.size();
  if ((!s.inline_only || !options.domains.empty()) && options.domains.size() != count)
    return unexpected{job_error::invalid};
  std::unique_ptr<detail::domain_routes> routes;
  if (count) {
    routes = std::make_unique<detail::domain_routes>(count, data->jobs.size());
    if (s.automatic)
      routes->domains[0].target = s.automatic->target;
    for (auto& b : options.domains) {
      if (!b.domain.index || b.domain.index > count || routes->domains[b.domain.index].target)
        return unexpected{job_error::invalid};
      routes->domains[b.domain.index].target = b.target;
    }
    for (std::size_t i = 1; i <= count; ++i) {
      auto& route = routes->domains[i];
      const auto affinity = data->affinities[i - 1];
      if (affinity != job_affinity::required && affinity != job_affinity::preferred)
        return unexpected{job_error::invalid};
      route.required = affinity == job_affinity::required;
      if (s.inline_only) {
        if (route.required)
          return unexpected{job_error::forbidden};
        route.target.reset();
      }
    }
  }
  auto prepared = prepare_run(state_, data, std::move(routes));
  if (!prepared)
    return unexpected{prepared.error()};
  auto run = std::move(*prepared);
  if (lifetime.on_retired || lifetime.cancellation.stop_possible()) {
    // 令牌可能已经取消，登记会同步回调。此时尚未发布，只会标记本次运行。
    run->lifetime = std::make_unique<detail::run_state::lifetime_state>(
        std::move(lifetime),
        detail::run_state::lifetime_state::cancel_fn{[weak = std::weak_ptr{run}]() noexcept {
          if (auto live = weak.lock())
            job_run{std::move(live)}.request_cancel();
        }});
  }
  run->work->prepare_samples(options.observer, options.measure_waits);
  run->options.subgraphs = options.subgraphs;
  run->options.failure_policy = options.failure_policy;
  {
    std::unique_lock lock{s.mutex};
    if (s.closed)
      return unexpected{job_error::closed};
    // 宿主预留许可时可重入并移动参数句柄，不能把替换后的参数发布给节点。
    if (binding.get() != original_address || binding.owner_before(original_binding) ||
        original_binding.owner_before(binding))
      return unexpected{job_error::invalid};
    s.runs.push_back(run);
    if (data->busy.exchange(true)) {
      s.runs.pop_back();
      return unexpected{job_error::busy};
    }
    run->work->open_samples();
    run->work->binding = std::move(binding);
    s.changed.notify_all();
    run->finish_if_ready(std::move(lock));
  }
  dispatch(run);
  return job_run{std::move(run)};
}
void scheduler::close() noexcept {
  std::unique_lock lock{state_->mutex};
  state_->closed = true;
  state_->release_idle_drivers(lock);
}
bool scheduler::drained() const noexcept {
  std::lock_guard lock{state_->mutex};
  return state_->runs.empty() && !state_->deliveries;
}
std::size_t scheduler::pump(std::size_t budget) noexcept {
  if (executing_job)
    return 0;
  auto& s = *state_;
  CAORS_PROFILE_SCOPE("jobs.pump");
  std::size_t done{};
  while (done < budget) {
    std::shared_ptr<detail::run_state> run;
    std::optional<job_id> id;
    {
      std::lock_guard lock{s.mutex};
      for (std::size_t i = 0; i < s.runs.size(); ++i) {
        s.cursor %= s.runs.size();
        const auto& candidate = s.runs[s.cursor++];
        id = candidate->claim();
        if (id) {
          run = candidate;
          break;
        }
      }
    }
    if (!run)
      break;
    run->execute(*id);
    dispatch(run);
    ++done;
  }
  return done;
}
result<std::size_t, job_error> scheduler::pump(const job_run& handle, std::size_t budget) noexcept {
  // 节点或完成回调可能替换宿主持有的句柄，本轮始终推进入口处的 Run。
  const auto run = handle.state_;
  if (!run || run->owner != state_)
    return unexpected{job_error::invalid};
  if (executing_job)
    return unexpected{job_error::forbidden};
  CAORS_PROFILE_SCOPE("jobs.pump");
  std::size_t done{};
  while (done < budget) {
    std::optional<job_id> id;
    std::shared_ptr<detail::run_state> target = run;
    {
      std::lock_guard lock{run->owner->mutex};
      id = run->claim();
      if (!id && run->work && run->total_nodes) {
        for (auto& candidate : run->owner->runs) {
          if (candidate->root == run.get() && (id = candidate->claim())) {
            target = candidate;
            break;
          }
        }
      }
    }
    if (!id)
      break;
    target->execute(*id);
    dispatch(target);
    ++done;
  }
  return done;
}
result<job_status, job_error> execute_inline(const job_graph& graph) {
  return execute_inline(graph, job_run_options{});
}
result<job_status, job_error> execute_inline(const job_graph& graph, job_run_options options) {
  std::shared_ptr<const void> empty;
  return scheduler::inline_bound(graph, empty, options);
}
result<job_status, job_error> scheduler::inline_bound(const job_graph& graph,
                                                      std::shared_ptr<const void>& binding,
                                                      job_run_options options) {
  if (executing_job)
    return unexpected{job_error::forbidden};
  scheduler local{manual_drive};
  local.state_->inline_only = true;
  auto run = local.submit_bound(graph, binding, options);
  if (!run)
    return unexpected{run.error()};
  local.pump((std::numeric_limits<std::size_t>::max)());
  return run->status();
}
result<job_status, job_error> scheduler::help_until(const job_run& run) {
  if (run.state_->owner != state_)
    return unexpected{job_error::invalid};
  if (!may_block() || run.state_->multi_domain)
    return unexpected{job_error::forbidden};
  while (!run.ready()) {
    if (pump(1))
      continue;
    std::unique_lock lock{state_->mutex};
    state_->changed.wait(lock, [&] {
      return terminal(run.state_->status) ||
             std::any_of(state_->runs.begin(), state_->runs.end(),
                         [](const auto& r) { return r->available(); });
    });
  }
  return run.status();
}
} // namespace caors::jobs

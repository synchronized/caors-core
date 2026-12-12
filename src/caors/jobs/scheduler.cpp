// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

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
bool terminal(job_status s) noexcept {
  return s == job_status::succeeded || s == job_status::cancelled || s == job_status::failed;
}
thread_local bool executing_job{};
struct job_guard {
  bool previous = std::exchange(executing_job, true);
  ~job_guard() { executing_job = previous; }
};
bool may_block() noexcept {
  return config::has_background_threads && !executing_job && !execution::current_executor();
}
}
namespace detail {
struct node_execution {
  const void* binding{};
  std::atomic<bool> failed{};
  std::optional<memory::arena_scope> scratch;
};
struct graph_data {
  std::vector<job_function> jobs;
  std::vector<std::vector<job_id>> edges;
  std::vector<std::size_t> indegrees;
  std::vector<std::vector<job_id>> levels;
  std::atomic<bool> busy{};
};
struct scheduler_state {
  struct executor_drive {
    execution::executor_ref target;
    std::size_t budget, max_pumps;
  };
  scheduler_state() = default;
  scheduler_state(execution::executor_ref executor, std::size_t size, std::size_t width)
      : automatic(executor_drive{executor, size, width}) {}
  struct shared_drive {
    explicit shared_drive(job_driver_options opts)
        : options(opts), slots(0), active(opts.slots, false) {
      slots.reserve(opts.slots);
    }
    job_driver_options options;
    std::vector<execution::driver_slot> slots;
    std::vector<bool> active;
  };
  std::unique_ptr<shared_drive> shared;
  const std::optional<executor_drive> automatic;
  std::mutex mutex;
  std::condition_variable changed;
  std::vector<std::shared_ptr<run_state>> runs;
  std::size_t cursor{}, deliveries{};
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
struct run_state {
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
    std::vector<execution::continuation_permit> permits;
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
                  const std::optional<scheduler_state::executor_drive>& drive)
        : graph(std::move(data)), indegrees(graph->indegrees), taken(indegrees.size()),
          resolved_nodes(0), remaining(indegrees.size()) {
      // 接纳阶段的空向量也使用长度构造，使 MSVC Debug 迭代器代理的分配失败可展开。
      resolved_nodes.reserve(remaining);
      if (drive)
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
    std::size_t next_node{}, ready_count{}, remaining{}, running{};
    bool any_failed{};

    void make_ready(job_id id) noexcept {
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
        while (taken[resolved_nodes[next_node]])
          ++next_node;
        id = resolved_nodes[next_node++];
      }
      taken[id] = true;
      --ready_count;
      if (automatic)
        --automatic->batches[automatic->batch_of[id]].available;
      ++running;
      return id;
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
    using callback = core::unique_function<void(job_status) noexcept>;
    explicit completion_node(callback&& cb) noexcept : notify(std::move(cb)) {}
    callback notify;
    std::unique_ptr<completion_node> next;
  };

  run_state(std::shared_ptr<scheduler_state> scheduler, std::shared_ptr<graph_data> graph)
      : owner(std::move(scheduler)),
        work(std::make_unique<run_workspace>(std::move(graph), owner->automatic)) {}
  std::shared_ptr<scheduler_state> owner;
  std::unique_ptr<run_workspace> work;
  std::unique_ptr<completion_node> callbacks;
  completion_node* last_callback{};
  std::size_t active_pumps{};
  job_status status{job_status::pending};
  std::atomic<bool> cancel_requested{};

  bool available() const noexcept { return work && !cancel_requested && work->ready_count; }

  // 调用方持调度锁。成功认领后 running 保证工作区一直存活到 resolve。
  std::optional<job_id> claim(batch_cursor* preferred = nullptr) noexcept {
    if (!available())
      return {};
    status = job_status::running;
    return work->claim(preferred);
  }

  void execute(job_id id) noexcept {
    bool failed;
    {
      job_guard guard;
      node_execution node;
      node.binding = work->binding.get();
      job_context ctx{cancel_requested, node};
      work->graph->jobs[id](ctx);
      failed = node.failed;
    }
    std::unique_lock lock{owner->mutex};
    work->resolve(id, failed, cancel_requested);
    owner->changed.notify_all();
    finish_if_ready(std::move(lock));
  }

  void finish_if_ready(std::unique_lock<std::mutex> lock) noexcept {
    if (!work || work->running || (work->remaining && !cancel_requested))
      return;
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
    lock.lock();
    std::erase_if(owner->runs, [this](const auto& run) { return run.get() == this; });
    owner->changed.notify_all();
    owner->release_idle_drivers(lock);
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
      demand += (std::min)({r->work->ready_count, drive.options.max_pumps_per_run - r->active_pumps,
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
execution::driver_action shared_turn(detail::scheduler_state& s, std::size_t index) noexcept {
  std::unique_lock lock{s.mutex};
  auto& drive = *s.shared;
  for (std::size_t n = 0; n < drive.options.batch_size; ++n) {
    std::shared_ptr<run_state> run;
    std::optional<job_id> id;
    for (std::size_t i = 0; i < s.runs.size(); ++i) {
      s.cursor %= s.runs.size();
      auto& candidate = s.runs[s.cursor++];
      if (candidate->active_pumps < drive.options.max_pumps_per_run && (id = candidate->claim())) {
        run = candidate;
        ++run->active_pumps;
        break;
      }
    }
    if (!run)
      break;
    lock.unlock();
    run->execute(*id);
    lock.lock();
    --run->active_pumps;
    wake_shared_locked(s);
    lock.unlock();
    run.reset();
    lock.lock();
  }
  for (auto& r : s.runs)
    if (r->available() && r->active_pumps < drive.options.max_pumps_per_run)
      return execution::driver_action::again;
  drive.active[index] = false;
  --s.deliveries;
  s.changed.notify_all();
  s.release_idle_drivers(lock);
  return execution::driver_action::idle;
}
// 每组完全就绪的节点提供一次有预算的驱动机会。普通队列满或关闭后仍可兑现。
void dispatch(const std::shared_ptr<run_state>& run) noexcept {
  auto& s = *run->owner;
  if (!s.automatic) {
    std::lock_guard lock{s.mutex};
    if (s.shared)
      wake_shared_locked(s);
    return;
  }
  for (;;) {
    execution::continuation_permit permit;
    run_state::batch_cursor cursor;
    {
      std::lock_guard lock{s.mutex};
      if (!run->work || run->cancel_requested || run->active_pumps == s.automatic->max_pumps)
        return;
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
      ++run->active_pumps;
    }
    execution::work_item pump{[run, cursor]() mutable noexcept {
      auto& s = *run->owner;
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
      {
        std::lock_guard lock{s.mutex};
        --run->active_pumps;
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

job_id job_graph_builder::add(job_function job) {
  const auto id = jobs_.size();
  edges_.emplace_back();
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
  jobs_.reserve(offset + count);
  edges_.resize(offset + count);
  for (job_id i = 0; i < count; ++i) {
    for (auto& successor : fragment.edges_[i])
      successor += offset;
    edges_[offset + i].swap(fragment.edges_[i]);
    jobs_.push_back(std::move(fragment.jobs_[i]));
  }
  fragment.edges_.clear();
  fragment.jobs_.clear();
  return offset;
}
result<job_graph, job_error> job_graph_builder::build() && {
  auto data = std::make_shared<detail::graph_data>();
  data->indegrees.resize(jobs_.size());
  for (job_id i = 0; i < jobs_.size(); ++i) {
    if (!jobs_[i])
      return unexpected{job_error::invalid};
    for (auto to : edges_[i])
      ++data->indegrees[to];
  }
  auto counts = data->indegrees;
  std::vector<job_id> level;
  for (job_id i = 0; i < counts.size(); ++i)
    if (!counts[i])
      level.push_back(i);
  std::size_t visited{};
  while (!level.empty()) {
    visited += level.size();
    std::vector<job_id> next;
    for (auto id : level)
      for (auto to : edges_[id])
        if (!--counts[to])
          next.push_back(to);
    data->levels.push_back(std::move(level));
    level = std::move(next);
  }
  if (visited != jobs_.size())
    return unexpected{job_error::cycle};
  data->jobs = std::move(jobs_);
  data->edges = std::move(edges_);
  return job_graph{std::move(data)};
}
bool job_context::stop_requested() const noexcept { return node_.failed || cancelled_; }
const void* job_context::binding_address() const noexcept { return node_.binding; }
void job_context::fail() noexcept { node_.failed = true; }
memory::memory_resource& job_context::scratch_resource() const noexcept {
  if (!node_.scratch) {
    // 与宿主的 thread_scratch 分开，协助执行或嵌套轮询时只回滚本节点的临时分配。
    thread_local memory::arena_resource arena;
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
  if (terminal(run->status) || run->cancel_requested.exchange(true))
    return false;
  run->finish_if_ready(std::move(lock));
  return true;
}
result<job_status, job_error> job_run::wait() const {
  if (!may_block())
    return unexpected{job_error::forbidden};
  auto& s = *state_->owner;
  std::unique_lock lock{s.mutex};
  s.changed.wait(lock, [&] { return terminal(state_->status); });
  return state_->status;
}
void job_run::on_complete(core::unique_function<void(job_status) noexcept> cb) const {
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
scheduler::scheduler(execution::executor_ref target, std::size_t budget, std::size_t width)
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
scheduler::with_drivers(execution::driver_executor_ref target, job_driver_options opts) {
  if (!opts.batch_size || !opts.slots || !opts.max_pumps_per_run)
    return unexpected{job_error::invalid};
  auto instance = std::make_unique<scheduler>(manual_drive);
  auto drive = std::make_unique<detail::scheduler_state::shared_drive>(opts);
  std::weak_ptr<detail::scheduler_state> owner = instance->state_;
  for (std::size_t i = 0; i < opts.slots; ++i) {
    execution::driver_callback cb{[owner, i]() noexcept {
      if (auto s = owner.lock())
        return shared_turn(*s, i);
      return execution::driver_action::stop;
    }};
    auto slot = target.reserve_driver(std::move(cb));
    if (!slot) {
      switch (slot.error()) {
      case execution::submit_error::closed:
        return unexpected{job_error::closed};
      case execution::submit_error::full:
        return unexpected{job_error::full};
      case execution::submit_error::out_of_memory:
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
  return submit_bound(graph, empty);
}
result<job_run, job_error> scheduler::submit_bound(const job_graph& graph,
                                                   std::shared_ptr<const void>& binding) {
  auto& s = *state_;
  // 预留许可会调用宿主执行器。即使它替换了传入的句柄，接纳和释放也必须针对同一张图。
  const auto data = graph.data_;
  const auto* original_address = binding.get();
  const std::weak_ptr<const void> original_binding = binding;
  if (!data)
    return unexpected{job_error::invalid};
  {
    std::lock_guard lock{s.mutex};
    if (s.closed)
      return unexpected{job_error::closed};
    if (data->busy)
      return unexpected{job_error::busy};
  }
  auto run = std::make_shared<detail::run_state>(state_, data);
  if (auto& schedule = run->work->automatic; schedule) {
    schedule->permits.reserve(schedule->batches.size());
    for (std::size_t i = 0; i < schedule->batches.size(); ++i) {
      auto permit = s.automatic->target.reserve_continuation();
      if (!permit) {
        if (permit.error() == execution::submit_error::out_of_memory)
          return unexpected{job_error::out_of_memory};
        return unexpected{permit.error() == execution::submit_error::closed ? job_error::closed
                                                                            : job_error::full};
      }
      schedule->permits.push_back(std::move(*permit));
    }
  }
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
  std::size_t done{};
  while (done < budget) {
    std::optional<job_id> id;
    {
      std::lock_guard lock{run->owner->mutex};
      id = run->claim();
    }
    if (!id)
      break;
    run->execute(*id);
    dispatch(run);
    ++done;
  }
  return done;
}
result<job_status, job_error> execute_inline(const job_graph& graph) {
  std::shared_ptr<const void> empty;
  return scheduler::inline_bound(graph, empty);
}
result<job_status, job_error> scheduler::inline_bound(const job_graph& graph,
                                                      std::shared_ptr<const void>& binding) {
  if (executing_job)
    return unexpected{job_error::forbidden};
  scheduler local{manual_drive};
  auto run = local.submit_bound(graph, binding);
  if (!run)
    return unexpected{run.error()};
  local.pump((std::numeric_limits<std::size_t>::max)());
  return run->status();
}
result<job_status, job_error> scheduler::help_until(const job_run& run) {
  if (run.state_->owner != state_)
    return unexpected{job_error::invalid};
  if (!may_block())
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

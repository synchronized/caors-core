// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/profiling/profiling.h"
#include "caors/execution/detail/bounded_queue.h"
#include "caors/execution/current.h"
#include "caors/memory/resource.h"
#include "scoped_binding.h"

#include <algorithm>
#include <new>

namespace caors {
namespace {
thread_local const executor_ref* active_executor = nullptr;
}

std::optional<executor_ref> current_executor() noexcept {
  return active_executor ? std::optional{*active_executor} : std::nullopt;
}

namespace detail {

// 队列锁保护轮次状态。排队时链表借用稳定地址，最后一次完成后在锁外销毁回调。
struct driver_state {
  enum class phase { idle, queued, running, released };
  explicit driver_state(bounded_queue& queue) noexcept : owner(queue) { entry.driver = this; }
  bounded_queue& owner;
  bounded_queue::slot entry;
  phase current = phase::idle;
  bool wake{}, stopping{};
  driver_callback callback;
  std::shared_ptr<driver_state> keep_alive;
  void enqueue() noexcept {
    current = phase::queued;
    owner.append(entry);
    if (owner.wake_)
      owner.wake_->notify_one();
  }
  bool schedule() noexcept {
    std::lock_guard lock{owner.mutex_};
    if (stopping || current == phase::released)
      return false;
    if (current == phase::idle)
      enqueue();
    else if (current == phase::running)
      wake = true;
    return true;
  }
  void retire(std::unique_lock<std::mutex>& lock) noexcept {
    current = phase::released;
    lock.unlock();
    auto* queue = &owner;
    auto self = std::move(keep_alive);
    {
      driver_callback retired{std::move(callback)};
    }
    self.reset();
    lock.lock();
    queue->complete();
  }
  void stop() noexcept {
    std::unique_lock lock{owner.mutex_};
    stopping = true;
    if (current == phase::idle)
      retire(lock);
  }
  void execute(std::unique_lock<std::mutex>& lock) noexcept {
    if (stopping) {
      retire(lock);
      return;
    }
    current = phase::running;
    auto* observer = owner.parent_ ? owner.parent_->observer_ : owner.observer_;
    lock.unlock();
    driver_action action;
    {
      scoped_binding context{active_executor, owner.executor_};
      const auto start =
          observer ? bounded_queue::clock::now() : bounded_queue::clock::time_point{};
      {
        CAORS_PROFILE_SCOPE("execution.driver");
        action = callback();
      }
      if (observer)
        observer->completed(start, bounded_queue::clock::now());
    }
    lock.lock();
    if (stopping || action == driver_action::stop) {
      retire(lock);
      return;
    }
    const auto again = std::exchange(wake, false);
    if (again || action == driver_action::again)
      enqueue();
    else
      current = phase::idle;
  }
};

result<driver_slot, submit_error>
bounded_queue::reserve_driver(driver_callback&& callback) noexcept {
  if (!callback || serial_)
    return unexpected{submit_error::invalid};
  {
    std::lock_guard lock{mutex_};
    if (closed_)
      return unexpected{submit_error::closed};
  }
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    auto state = std::allocate_shared<driver_state>(
        std::pmr::polymorphic_allocator<driver_state>{normal_slots_.get_allocator().resource()},
        *this);
    {
      std::lock_guard lock{mutex_};
      if (closed_)
        return unexpected{submit_error::closed};
      ++outstanding_;
    }
    state->callback = std::move(callback);
    state->keep_alive = state;
    return driver_slot{std::move(state)};
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{submit_error::out_of_memory};
  }
#endif
}

bounded_queue::bounded_queue(executor_ref executor, std::size_t queue_capacity,
                             continuation_slots continuation_capacity,
                             caors::memory_resource& resource,
                             std::condition_variable* wake, executor_ref* serial,
                             bounded_queue* parent)
    : executor_(executor), normal_slots_(queue_capacity, &resource),
      initial_slots_(continuation_capacity.initial_capacity, &resource),
      // MSVC 的迭代器调试会分配容器代理。用零元素构造，让这次分配失败能传回调用方。
      extra_blocks_(0, &resource), allow_growth_(continuation_capacity.allow_growth),
      mutex_(parent ? parent->mutex_ : local_mutex_), parent_(parent), wake_(wake),
      serial_(serial) {
  for (auto& entry : normal_slots_)
    entry.next = std::exchange(normal_free_, &entry);
  link_continuations(initial_slots_);
}

void bounded_queue::link_continuations(std::span<continuation_slot> slots) noexcept {
  for (auto& entry : slots) {
    entry.owner = this;
    entry.continuation = true;
    entry.next = std::exchange(continuation_free_, &entry);
  }
}

struct lane_storage {
  executor_lane handle;
  bounded_queue queue;
  lane_storage* next{};
  lane_storage(bounded_queue& root, executor_lane_options options,
               caors::memory_resource& resource)
      : queue(executor_ref{handle}, options.queue_capacity, options.continuation_capacity, resource,
              root.wake_, nullptr, &root) {
    handle.queue_ = &queue;
    queue.weight_ = options.weight;
    queue.max_concurrency_ = options.max_concurrency;
  }
};
result<executor_lane*, submit_error> bounded_queue::create_lane(executor_lane_options options) {
  if (!options.weight || !options.max_concurrency || parent_ || serial_)
    return unexpected{submit_error::invalid};
  {
    std::lock_guard lock{mutex_};
    if (closed_)
      return unexpected{submit_error::closed};
  }
  auto* resource = normal_slots_.get_allocator().resource();
  lane_storage* storage;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    storage = caors::make<lane_storage>(resource, *this, options, *resource);
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    return unexpected{submit_error::out_of_memory};
  } catch (const std::length_error&) {
    return unexpected{submit_error::full};
  }
#endif
  std::unique_lock lock{mutex_};
  if (closed_) {
    lock.unlock();
    caors::destroy(storage, resource);
    return unexpected{submit_error::closed};
  }
  storage->next = std::exchange(owned_lanes_, storage);
  storage->queue.next_lane_ = std::exchange(next_lane_, &storage->queue);
  return &storage->handle;
}
bounded_queue::~bounded_queue() {
  while (owned_lanes_) {
    auto* node = owned_lanes_;
    owned_lanes_ = node->next;
    caors::destroy(node, normal_slots_.get_allocator().resource());
  }
  if (outstanding_ || polling_ || in_flight_)
    CAORS_FATAL("bounded_queue destroyed with outstanding work");
}

result<bounded_queue::slot*, submit_error> bounded_queue::acquire(slot*& free) noexcept {
  std::lock_guard lock{mutex_};
  return take_locked(free);
}

result<bounded_queue::slot*, submit_error> bounded_queue::take_locked(slot*& free) noexcept {
  if (closed_)
    return unexpected{submit_error::closed};
  if (!free)
    return unexpected{submit_error::full};
  ++outstanding_;
  return std::exchange(free, free->next);
}

result<void, submit_error> bounded_queue::try_post(work_item&& item) noexcept {
  if (!item)
    return unexpected{submit_error::invalid};
  auto entry = acquire(normal_free_);
  if (!entry)
    return unexpected{entry.error()};
  return publish(**entry, item);
}

result<continuation_permit, submit_error> bounded_queue::reserve_continuation() noexcept {
  auto entry = acquire(continuation_free_);
  if (!entry && entry.error() == submit_error::full && allow_growth_)
    entry = grow_continuations();
  if (!entry)
    return unexpected{entry.error()};
  if (serial_) {
    auto permit = serial_->reserve_continuation();
    if (!permit) {
      std::lock_guard lock{mutex_};
      recycle(**entry);
      complete();
      return unexpected{permit.error()};
    }
    static_cast<continuation_slot&>(**entry).backing = std::move(*permit);
  }
  return continuation_permit{*entry, &finish_permit};
}

result<bounded_queue::slot*, submit_error> bounded_queue::grow_continuations() noexcept {
  // 扩容者串行申请稳定地址的块。分配期间仍允许投递、兑现、归还和关闭队列。
  std::lock_guard growth{growth_mutex_};
  auto entry = acquire(continuation_free_);
  if (entry || entry.error() != submit_error::full)
    return entry;
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    extra_blocks_.emplace_front();
#if CAORS_HAS_EXCEPTIONS
  } catch (const std::bad_alloc&) {
    // 申请期间可能已有席位归还，或队列已关闭。
    entry = acquire(continuation_free_);
    if (!entry && entry.error() == submit_error::full)
      return unexpected{submit_error::out_of_memory};
    return entry;
  }
#endif
  std::lock_guard lock{mutex_};
  link_continuations(extra_blocks_.front());
  return take_locked(continuation_free_);
}

void bounded_queue::finish_permit(void* token, work_item* item) noexcept {
  auto& entry = *static_cast<slot*>(token);
  if (item) {
    if (!entry.owner->publish(entry, *item))
      CAORS_FATAL("reserved continuation was rejected");
  } else {
    if (entry.owner->serial_)
      static_cast<continuation_slot&>(entry).backing.reset();
    std::lock_guard lock{entry.owner->mutex_};
    entry.owner->recycle(entry);
    entry.owner->complete();
  }
}

result<void, submit_error> bounded_queue::publish(slot& entry, work_item& item) noexcept {
  // 席位从接纳时起独占；用户捕获对象的移动和析构均在锁外执行。
  entry.item = std::move(item);
  if (serial_)
    return publish_serial(entry, item);
  std::lock_guard lock{mutex_};
  append(entry);
  if (wake_)
    wake_->notify_one();
  return {};
}

void bounded_queue::append(slot& entry) noexcept {
  entry.next = nullptr;
  if (tail_)
    tail_->next = &entry;
  else
    head_ = &entry;
  tail_ = &entry;
  ++queued_;
}

result<void, submit_error> bounded_queue::publish_serial(slot& entry, work_item& item) noexcept {
  // 底层 worker 可能在 try_post 返回前就已运行。提交者和驱动者各持一份席位，
  // 先观察到接纳的一方发布，双方都用完后才能让另一个任务重用席位。
  entry.phase = serial_phase::unpublished;
  entry.serial_users = 2;
  work_item turn{[this, &entry]() noexcept { run_serial_turn(entry); }};
  auto scheduled = entry.continuation
                       ? static_cast<continuation_slot&>(entry).backing.try_post(std::move(turn))
                       : serial_->try_post(std::move(turn));
  if (!scheduled) {
    item = std::move(entry.item);
    std::lock_guard lock{mutex_};
    recycle(entry);
    complete();
    return scheduled;
  }
  std::lock_guard lock{mutex_};
  if (entry.phase == serial_phase::unpublished) {
    append(entry);
    entry.phase = serial_phase::waiting;
  }
  release_serial_slot(entry);
  return {};
}

void bounded_queue::release_serial_slot(slot& entry) noexcept {
  if (--entry.serial_users == 0) {
    recycle(entry);
    complete();
  }
}

void bounded_queue::run_serial_turn(slot& entry) noexcept {
  std::unique_lock lock{mutex_};
  if (entry.phase == serial_phase::unpublished)
    append(entry);
  entry.phase = serial_phase::ready;
  if (polling_)
    return;
  polling_ = true;
  // 后到任务可先获底层调度。只消费已就绪的队首，其他 worker 无需等候用户回调。
  while (head_ && head_->phase == serial_phase::ready)
    execute_front(lock);
  polling_ = false;
}

void bounded_queue::recycle(slot& entry) noexcept {
  auto& free = entry.continuation ? continuation_free_ : normal_free_;
  entry.next = std::exchange(free, &entry);
}

void bounded_queue::complete() noexcept {
  if (--outstanding_ == 0 && closed_ && wake_)
    wake_->notify_all();
}

void bounded_queue::close() noexcept {
  std::lock_guard lock{mutex_};
  closed_ = true;
  if (!parent_)
    for (auto* p = next_lane_; p != this; p = p->next_lane_)
      p->closed_ = true;
  if (wake_)
    wake_->notify_all();
}

executor_state bounded_queue::state() const noexcept {
  std::lock_guard lock{mutex_};
  if (!closed_)
    return executor_state::accepting;
  return outstanding_locked() ? executor_state::draining : executor_state::stopped;
}

void bounded_queue::set_work_observer(work_observer* observer) noexcept {
  std::lock_guard lock{mutex_};
  observer_ = observer;
}

void bounded_queue::execute_front(std::unique_lock<std::mutex>& lock) noexcept {
  auto* entry = std::exchange(head_, head_->next);
  if (!head_)
    tail_ = nullptr;
  --queued_;
  if (entry->driver) {
    entry->driver->execute(lock);
    return;
  }
  auto* observer = parent_ ? parent_->observer_ : observer_;
  lock.unlock();
  {
    scoped_binding context{active_executor, executor_};
    work_item item{std::move(entry->item)};
    lock.lock();
    if (serial_)
      release_serial_slot(*entry);
    else
      recycle(*entry);
    lock.unlock();
    if (observer) {
      const auto begin = clock::now();
      {
        CAORS_PROFILE_DETAIL_SCOPE("execution.work_item");
        item();
      }
      observer->completed(begin, clock::now());
    } else {
      CAORS_PROFILE_DETAIL_SCOPE("execution.work_item");
      item();
    }
  }
  lock.lock();
  // 队列席位在运行前可重用，任务及其捕获对象析构后才算完成。
  if (!serial_)
    complete();
}

bool bounded_queue::outstanding_locked() const noexcept {
  if (outstanding_ || polling_ || in_flight_)
    return true;
  if (!parent_)
    for (auto* p = next_lane_; p != this; p = p->next_lane_)
      if (p->outstanding_ || p->in_flight_)
        return true;
  return false;
}
bounded_queue* bounded_queue::select_lane(bool snapshot) noexcept {
  auto* first = selected_;
  do {
    auto* candidate = selected_;
    if (candidate->head_ && candidate->in_flight_ < candidate->max_concurrency_ &&
        (!snapshot || candidate->snapshot_)) {
      if (!--credit_) {
        selected_ = candidate->next_lane_;
        credit_ = selected_->weight_;
      }
      return candidate;
    }
    selected_ = candidate->next_lane_;
    credit_ = selected_->weight_;
  } while (selected_ != first);
  return nullptr;
}
void bounded_queue::run_lane(bounded_queue& lane, std::unique_lock<std::mutex>& lock) noexcept {
  ++lane.in_flight_;
  lane.execute_front(lock);
  --lane.in_flight_;
  if (wake_ && (closed_ || lane.head_))
    wake_->notify_all();
}
#if CAORS_HAS_BACKGROUND_THREADS
void bounded_queue::run_worker() noexcept {
  std::unique_lock lock{mutex_};
  for (;;) {
    if (auto* lane = select_lane(false))
      run_lane(*lane, lock);
    else if (closed_ && !outstanding_locked())
      return;
    else
      wake_->wait(lock);
  }
}
#endif
std::size_t bounded_queue::poll_batch(std::size_t count, const clock::duration* budget) noexcept {
  // 计入取锁及空轮询成本，区间析构发生在解锁之后。
  CAORS_PROFILE_SCOPE("execution.poll_batch");
  const auto start = budget ? clock::now() : clock::time_point{};
  std::unique_lock lock{mutex_};
  if (polling_)
    return 0;
  polling_ = true;
  auto* p = this;
  do {
    p->snapshot_ = p->queued_;
    p = p->next_lane_;
  } while (p != this);
  std::size_t executed{};
  while (executed < count && (!budget || clock::now() - start < *budget)) {
    auto* lane = select_lane(true);
    if (!lane)
      break;
    --lane->snapshot_;
    run_lane(*lane, lock);
    ++executed;
  }
  polling_ = false;
  return executed;
}
} // namespace detail
result<void, submit_error> executor_lane::try_post(work_item&& w) noexcept {
  return queue_->try_post(std::move(w));
}
result<continuation_permit, submit_error> executor_lane::reserve_continuation() noexcept {
  return queue_->reserve_continuation();
}
result<driver_slot, submit_error> executor_lane::reserve_driver(driver_callback&& cb) noexcept {
  return queue_->reserve_driver(std::move(cb));
}
void executor_lane::close() noexcept { queue_->close(); }
executor_state executor_lane::state() const noexcept { return queue_->state(); }
driver_slot::~driver_slot() { stop(); }
driver_slot& driver_slot::operator=(driver_slot&& other) noexcept {
  if (this != &other) {
    stop();
    state_ = std::move(other.state_);
  }
  return *this;
}
bool driver_slot::request_schedule() const noexcept { return state_ && state_->schedule(); }
void driver_slot::stop() const noexcept {
  if (state_)
    state_->stop();
}
} // namespace caors

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/detail/bounded_queue.h"

#include <algorithm>

namespace caors::execution::detail {

bounded_queue::bounded_queue(std::size_t queue_capacity, std::size_t continuation_capacity,
                             memory_resource& resource, std::condition_variable* wake)
    : normal_slots_(queue_capacity, &resource),
      continuation_slots_(continuation_capacity, &resource), wake_(wake) {
  for (auto& entry : normal_slots_)
    entry.next = std::exchange(normal_free_, &entry);
  for (auto& entry : continuation_slots_) {
    entry.owner = this;
    entry.continuation = true;
    entry.next = std::exchange(continuation_free_, &entry);
  }
}

bounded_queue::~bounded_queue() {
  if (outstanding_ || polling_)
    CAORS_FATAL("bounded_queue destroyed with outstanding work");
}

result<void, submit_error> bounded_queue::try_post(work_item&& item) noexcept {
  if (!item)
    return unexpected{submit_error::invalid};
  slot* entry;
  {
    std::lock_guard lock{mutex_};
    if (closed_)
      return unexpected{submit_error::closed};
    if (!normal_free_)
      return unexpected{submit_error::full};
    entry = std::exchange(normal_free_, normal_free_->next);
    ++outstanding_;
  }
  publish(*entry, item);
  return {};
}

result<continuation_permit, submit_error> bounded_queue::reserve_continuation() noexcept {
  std::lock_guard lock{mutex_};
  if (closed_)
    return unexpected{submit_error::closed};
  if (!continuation_free_)
    return unexpected{submit_error::full};
  auto* entry = std::exchange(continuation_free_, continuation_free_->next);
  ++outstanding_;
  return continuation_permit{entry, &finish_permit};
}

void bounded_queue::finish_permit(void* token, work_item* item) noexcept {
  auto& entry = *static_cast<slot*>(token);
  if (item) {
    entry.owner->publish(entry, *item);
  } else {
    std::lock_guard lock{entry.owner->mutex_};
    entry.owner->recycle(entry);
    entry.owner->complete();
  }
}

void bounded_queue::publish(slot& entry, work_item& item) noexcept {
  // 席位从接纳时起独占；用户捕获对象的移动和析构均在锁外执行。
  entry.item = std::move(item);
  std::lock_guard lock{mutex_};
  entry.next = nullptr;
  if (tail_)
    tail_->next = &entry;
  else
    head_ = &entry;
  tail_ = &entry;
  ++queued_;
  if (wake_)
    wake_->notify_one();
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
  if (wake_)
    wake_->notify_all();
}

executor_state bounded_queue::state() const noexcept {
  std::lock_guard lock{mutex_};
  if (!closed_)
    return executor_state::accepting;
  return outstanding_ || polling_ ? executor_state::draining : executor_state::stopped;
}

void bounded_queue::execute_front(std::unique_lock<std::mutex>& lock) noexcept {
  auto* entry = std::exchange(head_, head_->next);
  if (!head_)
    tail_ = nullptr;
  --queued_;
  lock.unlock();
  {
    work_item item{std::move(entry->item)};
    lock.lock();
    recycle(*entry);
    lock.unlock();
    item();
  }
  lock.lock();
  // 队列席位在运行前可重用，任务及其捕获对象析构后才算完成。
  complete();
}

#if CAORS_HAS_BACKGROUND_THREADS
void bounded_queue::run_worker() noexcept {
  std::unique_lock lock{mutex_};
  for (;;) {
    wake_->wait(lock, [this] { return head_ || (closed_ && outstanding_ == 0); });
    if (!head_)
      return;
    execute_front(lock);
  }
}
#endif

std::size_t bounded_queue::poll_batch(std::size_t count, const clock::duration* budget) noexcept {
  const auto start = budget ? clock::now() : clock::time_point{};
  std::unique_lock lock{mutex_};
  if (polling_)
    return 0;
  polling_ = true;
  count = (std::min)(count, queued_);
  std::size_t executed = 0;
  while (executed < count && (!budget || clock::now() - start < *budget)) {
    execute_front(lock);
    ++executed;
  }
  polling_ = false;
  return executed;
}

} // namespace caors::execution::detail

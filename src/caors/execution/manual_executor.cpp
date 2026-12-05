// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/manual_executor.h"

#include <algorithm>
#include <limits>

namespace caors::execution {

manual_executor::manual_executor(std::size_t queue_capacity, std::size_t continuation_capacity,
                                 memory_resource& resource)
    : normal_slots_(queue_capacity, &resource),
      continuation_slots_(continuation_capacity, &resource) {
  for (auto& entry : normal_slots_)
    entry.next = std::exchange(normal_free_, &entry);
  for (auto& entry : continuation_slots_) {
    entry.owner = this;
    entry.continuation = true;
    entry.next = std::exchange(continuation_free_, &entry);
  }
}

manual_executor::~manual_executor() {
  if (outstanding_ || polling_)
    CAORS_FATAL("manual_executor destroyed with outstanding work");
}

result<void, submit_error> manual_executor::try_post(work_item&& item) noexcept {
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

result<continuation_permit, submit_error> manual_executor::reserve_continuation() noexcept {
  std::lock_guard lock{mutex_};
  if (closed_)
    return unexpected{submit_error::closed};
  if (!continuation_free_)
    return unexpected{submit_error::full};
  auto* entry = std::exchange(continuation_free_, continuation_free_->next);
  ++outstanding_;
  return continuation_permit{entry, &finish_permit};
}

void manual_executor::finish_permit(void* token, work_item* item) noexcept {
  auto& entry = *static_cast<slot*>(token);
  if (item) {
    entry.owner->publish(entry, *item);
  } else {
    std::lock_guard lock{entry.owner->mutex_};
    entry.owner->recycle(entry);
  }
}

void manual_executor::publish(slot& entry, work_item& item) noexcept {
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
}

void manual_executor::recycle(slot& entry) noexcept {
  auto& free = entry.continuation ? continuation_free_ : normal_free_;
  entry.next = std::exchange(free, &entry);
  --outstanding_;
}

void manual_executor::close() noexcept {
  std::lock_guard lock{mutex_};
  closed_ = true;
}

executor_state manual_executor::state() const noexcept {
  std::lock_guard lock{mutex_};
  if (!closed_)
    return executor_state::accepting;
  return outstanding_ || polling_ ? executor_state::draining : executor_state::stopped;
}

std::size_t manual_executor::poll() noexcept {
  return poll_n((std::numeric_limits<std::size_t>::max)());
}

std::size_t manual_executor::poll_n(std::size_t count) noexcept {
  return poll_batch(count, nullptr);
}

std::size_t manual_executor::poll_for(clock::duration budget) noexcept {
  return poll_batch((std::numeric_limits<std::size_t>::max)(), &budget);
}

std::size_t manual_executor::poll_batch(std::size_t count, const clock::duration* budget) noexcept {
  const auto start = budget ? clock::now() : clock::time_point{};
  std::unique_lock lock{mutex_};
  if (polling_)
    return 0;
  polling_ = true;
  count = (std::min)(count, queued_);
  std::size_t executed = 0;
  while (executed < count && (!budget || clock::now() - start < *budget)) {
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
    ++executed;
  }
  polling_ = false;
  return executed;
}

} // namespace caors::execution

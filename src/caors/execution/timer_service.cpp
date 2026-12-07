// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/execution/timer_service.h"

#include "caors/memory/resource.h"

#include <algorithm>
#include <mutex>
#include <vector>
#if CAORS_HAS_BACKGROUND_THREADS
#include <condition_variable>
#include <thread>
#endif

namespace caors::execution {

struct timer_service::impl {
  struct entry {
    clock::time_point deadline;
    std::uint64_t id{};
    work_item item;
    work_item on_cancel;
    continuation_permit permit;
    entry* next{};
  };

  caors::memory::memory_resource& resource;
  std::pmr::vector<entry> slots;
  std::pmr::vector<entry*> heap;
  entry* free{};
  std::uint64_t last_id{};
  std::mutex mutex;
  bool closed{};
#if CAORS_HAS_BACKGROUND_THREADS
  std::condition_variable wake;
  std::thread worker;
#endif

  impl(std::size_t capacity, caors::memory::memory_resource& memory)
      : resource(memory), slots(capacity, &memory), heap(&memory) {
    heap.reserve(capacity);
    for (auto& slot : slots)
      slot.next = std::exchange(free, &slot);
#if CAORS_HAS_BACKGROUND_THREADS
    worker = std::thread{[this] { run(); }};
#endif
  }

  static bool later(const entry* a, const entry* b) noexcept {
    if (a->deadline == b->deadline)
      return a->id > b->id;
    return a->deadline > b->deadline;
  }

  void notify() noexcept {
#if CAORS_HAS_BACKGROUND_THREADS
    wake.notify_one();
#endif
  }

  result<entry*, submit_error> acquire() noexcept {
    std::lock_guard lock{mutex};
    if (closed)
      return unexpected{submit_error::closed};
    if (!free)
      return unexpected{submit_error::full};
    return std::exchange(free, free->next);
  }

  // 席位从取出到归还均为独占，用户捕获对象的移动、析构及外部投递均在锁外。
  void release(entry& slot) noexcept {
    slot.permit.reset();
    slot.item.reset();
    slot.on_cancel.reset();
    std::lock_guard lock{mutex};
    slot.next = std::exchange(free, &slot);
  }

  entry& pop_first() noexcept {
    std::pop_heap(heap.begin(), heap.end(), later);
    auto& slot = *heap.back();
    heap.pop_back();
    return slot;
  }

  void dispatch(entry& slot, work_item&& selected) noexcept {
    if (!selected) {
      release(slot);
      return;
    }
    work_item item{std::move(selected)};
    auto permit = std::move(slot.permit);
    // 目标 worker 可在投递返回前开始回调，先归还席位以允许容量为一的服务再次定时。
    release(slot);
    if (!permit.try_post(std::move(item)))
      CAORS_FATAL("timer continuation was rejected");
  }

  void post_first(std::unique_lock<std::mutex>& lock) noexcept {
    auto& slot = pop_first();
    lock.unlock();
    dispatch(slot, std::move(slot.item));
    lock.lock();
  }

#if CAORS_HAS_BACKGROUND_THREADS
  void run() noexcept {
    std::unique_lock lock{mutex};
    while (!closed) {
      if (heap.empty()) {
        wake.wait(lock);
      } else {
        const auto deadline = heap.front()->deadline;
        if (deadline <= clock::now())
          post_first(lock);
        else
          wake.wait_until(lock, deadline);
      }
    }
  }
#endif
};

timer_service::timer_service(std::size_t capacity, caors::memory::memory_resource& resource)
    : impl_(caors::make<impl>(&resource, capacity, resource)) {}

timer_service::~timer_service() {
  close();
#if CAORS_HAS_BACKGROUND_THREADS
  impl_->worker.join();
#endif
  caors::destroy(impl_, &impl_->resource);
}

result<timer_handle, submit_error> timer_service::schedule_at(clock::time_point deadline,
                                                              executor_ref target,
                                                              work_item&& item) noexcept {
  return schedule_at(deadline, target, std::move(item), {});
}

result<timer_handle, submit_error> timer_service::schedule_at(clock::time_point deadline,
                                                              executor_ref target, work_item&& item,
                                                              work_item&& on_cancel) noexcept {
  if (!item || &item == &on_cancel)
    return unexpected{submit_error::invalid};
  auto acquired = impl_->acquire();
  if (!acquired)
    return unexpected{acquired.error()};
  auto& slot = **acquired;
  auto permit = target.reserve_continuation();
  if (!permit) {
    impl_->release(slot);
    return unexpected{permit.error()};
  }
  slot.permit = std::move(*permit);
  slot.item = std::move(item);
  slot.on_cancel = std::move(on_cancel);
  slot.deadline = deadline;
  {
    std::lock_guard lock{impl_->mutex};
    if (!impl_->closed) {
      slot.id = ++impl_->last_id;
      if (!slot.id)
        CAORS_FATAL("timer handle id exhausted");
      impl_->heap.push_back(&slot);
      std::push_heap(impl_->heap.begin(), impl_->heap.end(), impl::later);
      if (impl_->heap.front() == &slot)
        impl_->notify();
      return timer_handle{this, slot.id};
    }
  }
  item = std::move(slot.item);
  on_cancel = std::move(slot.on_cancel);
  impl_->release(slot);
  return unexpected{submit_error::closed};
}

bool timer_service::cancel(timer_handle handle) noexcept {
  if (handle.owner_ != this)
    return false;
  std::unique_lock lock{impl_->mutex};
  if (impl_->closed)
    return false;
  auto& heap = impl_->heap;
  const auto it = std::find_if(heap.begin(), heap.end(),
                               [&](const impl::entry* slot) { return slot->id == handle.id_; });
  if (it == heap.end())
    return false;
  auto* slot = *it;
  if (it == heap.begin()) {
    impl_->pop_first();
    impl_->notify();
  } else {
    *it = heap.back();
    heap.pop_back();
    std::make_heap(heap.begin(), heap.end(), impl::later);
  }
  lock.unlock();
  impl_->dispatch(*slot, std::move(slot->on_cancel));
  return true;
}

std::size_t timer_service::poll(std::size_t limit) noexcept {
  const auto now = clock::now();
  std::unique_lock lock{impl_->mutex};
  limit = (std::min)(limit, impl_->heap.size());
  std::size_t posted = 0;
  while (posted < limit && !impl_->closed && !impl_->heap.empty() &&
         impl_->heap.front()->deadline <= now) {
    impl_->post_first(lock);
    ++posted;
  }
  return posted;
}

void timer_service::close() noexcept {
  std::unique_lock lock{impl_->mutex};
  impl_->closed = true;
  impl_->notify();
  while (!impl_->heap.empty()) {
    auto* slot = impl_->heap.back();
    impl_->heap.pop_back();
    lock.unlock();
    impl_->dispatch(*slot, std::move(slot->on_cancel));
    lock.lock();
  }
}

} // namespace caors::execution

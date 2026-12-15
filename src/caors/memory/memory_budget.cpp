// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_budget.h"
#include "budget_request.h"
#include "caors/memory/allocator.h"

#include <mutex>

namespace caors {

struct memory_budget::state {
  explicit state(std::size_t limit) noexcept : limit(limit) {}

  // 上限和已用量共同决定接纳结果，必须在同一临界区内检查并更新。
  std::mutex mutex;
  std::size_t limit;
  std::size_t used{};

  using request = detail::budget_request;
  request* head{};
  request* tail{};
  std::size_t waiting{};
  bool closed{};

  // 复用已摘下的节点串接通知，归还、取消和关闭路径都不需要分配。
  struct deliveries {
    request* first{};
    request** end = &first;
    void send() noexcept {
      while (first) {
        auto* current = first;
        first = current->next;
        current->notify(*current);
      }
    }
  };

  void finish(request& item, request::status outcome, deliveries& ready) noexcept {
    if (item.prev)
      item.prev->next = item.next;
    else
      head = item.next;
    if (item.next)
      item.next->prev = item.prev;
    else
      tail = item.prev;
    --waiting;
    item.outcome = outcome;
    item.next = nullptr;
    *ready.end = &item;
    ready.end = &item.next;
  }

  void drain(deliveries& ready) noexcept {
    while (head && head->bytes <= available()) {
      head->grant();
      finish(*head, request::status::granted, ready);
    }
  }

  std::size_t available() const noexcept { return used < limit ? limit - used : 0; }
};

memory_budget::memory_budget(std::size_t limit)
    : state_(std::allocate_shared<state>(caors::allocator<state>{}, limit)) {}

void memory_budget::set_limit(std::size_t bytes) noexcept {
  state::deliveries ready;
  {
    std::lock_guard lock{state_->mutex};
    state_->limit = bytes;
    // 降额后连非队首也可能永久无法满足。
    for (auto* item = state_->head; item;) {
      auto* next = item->next;
      if (!item->wait_for_growth && item->bytes > bytes)
        state_->finish(*item, detail::budget_request::status::oversized, ready);
      item = next;
    }
    state_->drain(ready);
  }
  ready.send();
}

memory_budget_snapshot memory_budget::snapshot() const noexcept {
  std::lock_guard lock{state_->mutex};
  return {state_->limit, state_->used, state_->available(), state_->used > state_->limit};
}

std::size_t memory_budget::limit() const noexcept { return snapshot().limit; }

std::size_t memory_budget::used() const noexcept { return snapshot().used; }

memory_budget::reservation memory_budget::try_reserve(std::size_t bytes) const noexcept {
  std::lock_guard lock{state_->mutex};
  if (bytes > state_->available())
    return {};
  state_->used += bytes;
  return {state_, bytes};
}

memory_budget::reservation::~reservation() {
  if (bytes_ != 0) {
    state::deliveries ready;
    {
      std::lock_guard lock{state_->mutex};
      state_->used -= bytes_;
      state_->drain(ready);
    }
    ready.send();
  }
}

memory_budget::reservation::reservation(reservation&& other) noexcept
    : state_(std::move(other.state_)), bytes_(std::exchange(other.bytes_, 0)) {}

memory_budget::reservation& memory_budget::reservation::operator=(reservation&& other) noexcept {
  reservation incoming{std::move(other)};
  state_.swap(incoming.state_);
  std::swap(bytes_, incoming.bytes_);
  return *this;
}

void detail::budget_request::grant() noexcept {
  owner.state_->used += bytes;
  value = memory_budget::reservation{owner.state_, bytes};
}

bool detail::budget_request::submit(std::size_t capacity, bool can_suspend) noexcept {
  auto& s = *owner.state_;
  std::lock_guard lock{s.mutex};
  if (outcome == status::cancelled)
    return false;
  if (s.closed)
    outcome = status::closed;
  else if (!wait_for_growth && bytes > s.limit)
    outcome = status::oversized;
  else if (!s.head && bytes <= s.available()) {
    grant();
    outcome = status::granted;
  } else if (s.waiting >= capacity)
    outcome = status::full;
  else if (!can_suspend)
    outcome = status::no_permit;
  else {
    prev = s.tail;
    if (prev)
      prev->next = this;
    else
      s.head = this;
    s.tail = this;
    ++s.waiting;
    outcome = status::waiting;
    return true;
  }
  return false;
}

void detail::budget_request::cancel() noexcept {
  auto& s = *owner.state_;
  memory_budget::state::deliveries ready;
  {
    std::lock_guard lock{s.mutex};
    if (outcome == status::initial)
      outcome = status::cancelled;
    else if (outcome == status::waiting) {
      s.finish(*this, status::cancelled, ready);
      s.drain(ready);
    }
  }
  ready.send();
}

void detail::budget_request::close(memory_budget& budget) noexcept {
  auto& s = *budget.state_;
  memory_budget::state::deliveries ready;
  {
    std::lock_guard lock{s.mutex};
    s.closed = true;
    while (s.head)
      s.finish(*s.head, status::closed, ready);
  }
  ready.send();
}

} // namespace caors

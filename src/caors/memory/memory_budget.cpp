// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/memory_budget.h"
#include "caors/memory/allocator.h"

#include <mutex>

namespace caors {

struct memory_budget::state {
  explicit state(std::size_t limit) noexcept : limit(limit) {}

  // 上限和已用量共同决定接纳结果，必须在同一临界区内检查并更新。
  std::mutex mutex;
  std::size_t limit;
  std::size_t used{};

  std::size_t available() const noexcept { return used < limit ? limit - used : 0; }
};

memory_budget::memory_budget(std::size_t limit)
    : state_(std::allocate_shared<state>(caors::allocator<state>{}, limit)) {}

void memory_budget::set_limit(std::size_t bytes) noexcept {
  std::lock_guard lock{state_->mutex};
  state_->limit = bytes;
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
    std::lock_guard lock{state_->mutex};
    state_->used -= bytes_;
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

} // namespace caors

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/resource_budget.h"
#include "caors/base/allocator.h"

#include <atomic>

namespace caors::core {

struct resource_budget::state {
  explicit state(std::size_t limit) noexcept : limit(limit) {}

  const std::size_t limit;
  std::atomic<std::size_t> used{0};
};

resource_budget::resource_budget(std::size_t limit)
    : state_(std::allocate_shared<state>(base::allocator<state>{}, limit)) {}

std::size_t resource_budget::limit() const noexcept { return state_->limit; }

std::size_t resource_budget::used() const noexcept {
  return state_->used.load(std::memory_order_relaxed);
}

resource_budget::reservation resource_budget::try_reserve(std::size_t bytes) const noexcept {
  if (bytes == 0)
    return {state_, 0};

  // 计数只约束额度，跨线程移交业务数据由调用方同步。先减后比可避免加法溢出。
  auto current = used();
  while (bytes <= state_->limit - current) {
    if (state_->used.compare_exchange_weak(current, current + bytes, std::memory_order_relaxed))
      return {state_, bytes};
  }
  return {};
}

resource_budget::reservation::~reservation() {
  if (bytes_ != 0)
    state_->used.fetch_sub(bytes_, std::memory_order_relaxed);
}

resource_budget::reservation::reservation(reservation&& other) noexcept
    : state_(std::move(other.state_)), bytes_(std::exchange(other.bytes_, 0)) {}

resource_budget::reservation&
resource_budget::reservation::operator=(reservation&& other) noexcept {
  reservation incoming{std::move(other)};
  state_.swap(incoming.state_);
  std::swap(bytes_, incoming.bytes_);
  return *this;
}

} // namespace caors::core

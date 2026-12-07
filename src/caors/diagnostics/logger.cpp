// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/log_buffer.h"

#include "caors/config.h"

#include <algorithm>
#include <limits>

namespace caors::diagnostics {
namespace {

// 共享 Runtime 内只维护一条线程局部调用链；A → B → A 也能定位到最初的接收端。
struct sink_scope {
  inline static thread_local sink_scope* current = nullptr;
  const log_sink* sink;
  sink_scope* previous;
  explicit sink_scope(const log_sink& target) noexcept : sink(&target), previous(current) {
    current = this;
  }
  ~sink_scope() { current = previous; }
  static bool contains(const log_sink& target) noexcept {
    for (auto* frame = current; frame; frame = frame->previous)
      if (frame->sink == &target)
        return true;
    return false;
  }
};

void count_drop(std::atomic<std::size_t>& count) noexcept {
  auto n = count.load(std::memory_order_relaxed);
  while (n != std::numeric_limits<std::size_t>::max() &&
         !count.compare_exchange_weak(n, n + 1, std::memory_order_relaxed)) {
  }
}

} // namespace

void logger::deliver(void* context, void (*send)(void*, log_sink&)) noexcept {
  if (sink_scope::contains(*sink_)) {
    count_drop(reentrant_);
    return;
  }
  sink_scope active{*sink_};
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    send(context, *sink_);
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    count_drop(failures_);
  }
#endif
}

log_buffer::log_buffer(std::size_t capacity, std::size_t text_bytes,
                       caors::memory::memory_resource* resource)
    : slots_(capacity, memory::allocator<log_record>{resource}),
      text_(capacity && text_bytes >= capacity
                ? memory::allocate_block(text_bytes, alignof(char), resource)
                : memory::memory_block{}),
      stride_(capacity ? text_bytes / capacity : 0) {}

void log_buffer::write(const log_record& record) noexcept {
  std::unique_lock lock{mutex_, std::try_to_lock};
  if (!lock || size_ == slots_.size() || record.category.size() > stride_ ||
      record.text.size() > stride_ - record.category.size()) {
    count_drop(dropped_);
    return;
  }
  const auto index = (head_ + size_) % slots_.size();
  auto& copy = slots_[index];
  copy = record;
  if (stride_) {
    auto* start = static_cast<char*>(text_.data()) + index * stride_;
    auto* middle = std::copy(record.category.begin(), record.category.end(), start);
    std::copy(record.text.begin(), record.text.end(), middle);
    copy.category = {start, record.category.size()};
    copy.text = {middle, record.text.size()};
  } else {
    copy.category = {};
    copy.text = {};
  }
  ++size_;
}

std::size_t log_buffer::drain(log_sink& destination) noexcept {
  if (this == &destination || sink_scope::contains(*this) || sink_scope::contains(destination))
    return 0;
  sink_scope source{*this};
  sink_scope target{destination};
  std::unique_lock lock{mutex_};
  const auto batch = size_;
  for (std::size_t i = 0; i < batch; ++i) {
    // 回调期间保留队首槽。生产者可继续写其他空槽，单消费者独占推进 head_。
    const auto& record = slots_[head_];
    lock.unlock();
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      destination.write(record);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      count_drop(failures_);
    }
#endif
    lock.lock();
    head_ = (head_ + 1) % slots_.size();
    --size_;
  }
  return batch;
}

} // namespace caors::diagnostics

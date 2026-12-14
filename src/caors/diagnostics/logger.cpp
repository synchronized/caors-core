// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/log_buffer.h"

#include "../base/utf8.h"
#include "caors/base/config.h"
#include "sink_scope.h"

#include <algorithm>

namespace caors::diagnostics {
namespace {

using sink_scope = detail::sink_scope<log_sink>;
using detail::count_drop;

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
                       caors::memory_resource* resource)
    : log_buffer(capacity, text_bytes, log_overflow::drop, resource) {}

log_buffer::log_buffer(std::size_t capacity, std::size_t text_bytes, log_overflow policy,
                       caors::memory_resource* resource)
    : slots_(capacity, caors::allocator<log_record>{resource}),
      text_(capacity && text_bytes >= capacity
                ? caors::allocate_block(text_bytes, alignof(char), resource)
                : caors::memory_block{}),
      stride_(capacity ? text_bytes / capacity : 0), policy_(policy) {}

std::uint64_t log_buffer::close() noexcept {
  std::lock_guard lock{mutex_};
  closed_ = true;
  return flush();
}

void log_buffer::write(const log_record& record) noexcept {
  auto reject = [this](log_drop reason) {
    count_drop(reasons_[static_cast<std::size_t>(reason)]);
    count_drop(dropped_);
  };
  std::unique_lock lock{mutex_, std::try_to_lock};
  if (!lock)
    return reject(log_drop::contention);
  if (closed_)
    return reject(log_drop::closed);
  if (size_ == slots_.size())
    return reject(log_drop::full);
  if (flush() == UINT64_MAX)
    return reject(log_drop::exhausted);
  auto available = stride_;
  for (auto field : {record.category, record.source, record.channel, record.result_category}) {
    if (field.size() > available)
      return reject(log_drop::oversized);
    available -= field.size();
  }
  auto text = record.text;
  if (policy_ == log_overflow::truncate_utf8 && !caors::detail::is_valid_utf8(text))
    return reject(log_drop::invalid_utf8);
  if (text.size() > available) {
    if (policy_ != log_overflow::truncate_utf8)
      return reject(log_drop::oversized);
    // 首个未保留字节为续字节时，退回所在码点的起点。
    while (available && (static_cast<unsigned char>(text[available]) & 0xc0U) == 0x80U)
      --available;
    text = text.substr(0, available);
    count_drop(truncated_);
  }
  const auto index = (head_ + size_) % slots_.size();
  auto& copy = slots_[index];
  copy = record;
  copy.truncated = record.truncated || text.size() != record.text.size();
  auto* cursor = static_cast<char*>(text_.data());
  if (stride_)
    cursor += index * stride_;
  auto store = [&](std::string_view field) -> std::string_view {
    if (field.empty())
      return {};
    auto* start = cursor;
    cursor = std::copy(field.begin(), field.end(), cursor);
    return {start, field.size()};
  };
  copy.category = store(record.category);
  copy.source = store(record.source);
  copy.channel = store(record.channel);
  copy.result_category = store(record.result_category);
  copy.text = store(text);
  ++size_;
  accepted_.fetch_add(1, std::memory_order_release);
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
    completed_.fetch_add(1, std::memory_order_release);
  }
  return batch;
}

} // namespace caors::diagnostics

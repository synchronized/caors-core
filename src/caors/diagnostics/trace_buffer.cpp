// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/trace_buffer.h"

#include "sink_scope.h"

#include <algorithm>

namespace caors::diagnostics {
namespace {
using clock_type = std::chrono::steady_clock;

// 同一 Runtime 内不同缓冲也不能相互结束区间。耗尽后不回绕。
capture_id next_capture() noexcept {
  static std::atomic<std::uint64_t> last{};
  auto value = last.load(std::memory_order_relaxed);
  while (value != UINT64_MAX) {
    if (last.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
      return {value + 1};
  }
  return {};
}
}
trace_buffer::trace_buffer(std::size_t capacity, memory_resource* resource)
    : slots_(capacity, allocator<captured_event>{resource}) {}

capture_id trace_buffer::start() noexcept {
  std::lock_guard lock{mutex_};
  if (active_)
    return {};
  auto next = next_capture();
  if (!next)
    return {};
  session_ = next;
  opened_ = clock_type::now();
  active_ = true;
  used_ = 0;
  return session_;
}
bool trace_buffer::stop(capture_id session) noexcept {
  std::lock_guard lock{mutex_};
  if (!active_ || session != session_)
    return false;
  const auto now = clock_type::now();
  for (std::size_t i = 0; i < used_; ++i)
    if (slots_[i].kind == trace_kind::span && slots_[i].incomplete)
      slots_[i].end = now;
  active_ = false;
  return true;
}
span_token trace_buffer::append(capture_id requested, trace_kind kind, std::string_view name,
                                trace_context context, const trace_event* zone) noexcept {
  std::unique_lock lock{mutex_, std::try_to_lock};
  if (!lock || !active_ || (!zone && requested != session_) || used_ == slots_.size() ||
      name.size() > slots_[used_].label.size() ||
      (zone && (zone->end < opened_ || zone->end < zone->begin))) {
    detail::count_drop(dropped_);
    return {};
  }
  auto& event = slots_[used_];
  event = {};
  event.kind = kind;
  event.context = context;
  event.session = session_;
  event.length = name.size();
  std::copy(name.begin(), name.end(), event.label.begin());
  event.begin = zone ? (std::max)(opened_, zone->begin) : clock_type::now();
  event.end = zone ? zone->end : event.begin;
  event.first_thread = zone ? zone->thread : std::this_thread::get_id();
  if (kind != trace_kind::span)
    event.last_thread = event.first_thread;
  event.incomplete = kind == trace_kind::span || (zone && zone->begin < opened_);
  return {session_, used_++};
}
void trace_buffer::write(const trace_event& event) {
  append({}, trace_kind::zone, event.name, {}, &event);
}
span_token trace_buffer::begin_span(capture_id session, std::string_view name,
                                    trace_context context) noexcept {
  return append(session, trace_kind::span, name, context, nullptr);
}
bool trace_buffer::instant(capture_id session, std::string_view name,
                           trace_context context) noexcept {
  return bool(append(session, trace_kind::instant, name, context, nullptr));
}
bool trace_buffer::end_span(span_token token) noexcept {
  std::unique_lock lock{mutex_, std::try_to_lock};
  if (!lock || !active_ || token.session != session_ || token.index >= used_ ||
      slots_[token.index].kind != trace_kind::span || !slots_[token.index].incomplete) {
    detail::count_drop(dropped_);
    return false;
  }
  auto& event = slots_[token.index];
  event.last_thread = std::this_thread::get_id();
  event.end = clock_type::now();
  event.incomplete = false;
  return true;
}
std::size_t trace_buffer::snapshot(capture_id session,
                                   std::span<captured_event> output) const noexcept {
  std::lock_guard lock{mutex_};
  if (!session || session != session_)
    return 0;
  auto count = (std::min)(output.size(), used_);
  if (count)
    std::copy_n(slots_.begin(), count, output.begin());
  return used_;
}
} // namespace caors::diagnostics

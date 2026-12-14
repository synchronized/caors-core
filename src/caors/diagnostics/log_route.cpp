// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/diagnostics/log_route.h"

#include <limits>
#include <new>

namespace caors::diagnostics {
namespace {
struct route_slot {
  std::mutex mutex;
  std::weak_ptr<log_route> current;
};

route_slot& slot() noexcept {
  // 宿主静态析构仍可发射。槽只弱引用服务，使用 Runtime 内的静态存储避免析构次序依赖。
  alignas(route_slot) static std::byte storage[sizeof(route_slot)];
  static auto* state = ::new (storage) route_slot{};
  return *state;
}
} // namespace

void set_default_log_route(const std::shared_ptr<log_route>& route) noexcept {
  auto& state = slot();
  std::weak_ptr<log_route> previous{route};
  std::lock_guard lock{state.mutex};
  previous.swap(state.current);
}

std::shared_ptr<log_route> default_log_route() noexcept {
  auto& state = slot();
  std::lock_guard lock{state.mutex};
  return state.current.lock();
}

log_route::log_route(std::shared_ptr<log_sink> sink, log_level minimum,
                     vector<channel_filter> filters)
    : sink_(std::move(sink)), minimum_(minimum), filters_(std::move(filters)) {
  target_.set_sink(sink_.get());
}

bool log_route::matches(std::string_view channel, log_level level) const noexcept {
  if (!sink_)
    return false;
  auto threshold = minimum_;
  std::size_t longest = 0;
  for (const auto& rule : filters_) {
    std::string_view prefix = rule.prefix;
    if (prefix.size() < longest || !channel.starts_with(prefix))
      continue;
    if (!prefix.empty() && channel.size() != prefix.size() && channel[prefix.size()] != '.')
      continue;
    threshold = rule.minimum;
    longest = prefix.size();
  }
  return level >= threshold;
}

bool log_route::enabled(std::string_view channel, log_level level) const noexcept {
  if (!matches(channel, level))
    return false;
  std::lock_guard lock{mutex_};
  return !closed_;
}

bool log_route::acquire(std::string_view channel, log_level level) noexcept {
  if (!matches(channel, level))
    return false;
  std::lock_guard lock{mutex_};
  if (closed_ || active_ == std::numeric_limits<std::size_t>::max())
    return false;
  ++active_;
  return true;
}

void log_route::release() noexcept {
  std::lock_guard lock{mutex_};
  --active_;
}

bool log_route::close() noexcept {
  std::lock_guard lock{mutex_};
  closed_ = true;
  return active_ == 0;
}
} // namespace caors::diagnostics

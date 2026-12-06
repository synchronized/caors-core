// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "domain.h"
#include <atomic>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace p03 {
namespace {
std::atomic<id> last{};
id issue() {
  id value = last.load(std::memory_order_relaxed);
  for (;;) {
    if (value == std::numeric_limits<id>::max())
      throw std::overflow_error{"类型编号耗尽"};
    if (last.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
      return value + 1;
  }
}

const detail::scalar_table& runtime_scalars() {
  static const auto table = [] {
    detail::scalar_table ids{};
    for (auto slot : detail::scalars::slots)
      if (!ids[slot])
        ids[slot] = issue();
    return ids;
  }();
  return table;
}

struct entry {
  id value;
  bool shared;
};
}

struct domain::state {
  std::mutex mutex;
  std::unordered_map<const void*, entry> entries;
};

domain::domain() : scalars_(runtime_scalars()), state_(std::make_unique<state>()) {}
domain::~domain() = default;

id domain::resolve(const void* token) {
  std::lock_guard guard(state_->mutex);
  auto pos = state_->entries.find(token);
  if (pos != state_->entries.end())
    return pos->second.value;
  const auto value = issue();
  state_->entries.emplace(token, entry{value, false});
  return value;
}

id domain::declare(const void* token) {
  std::lock_guard guard(state_->mutex);
  auto pos = state_->entries.find(token);
  if (pos != state_->entries.end())
    return pos->second.shared ? pos->second.value : 0;
  const auto value = issue();
  state_->entries.emplace(token, entry{value, true});
  return value;
}

binding domain::attach(const void* token, id key) {
  std::lock_guard guard(state_->mutex);
  const auto [pos, inserted] = state_->entries.try_emplace(token, entry{key, true});
  if (inserted)
    return binding::added;
  return pos->second.shared && pos->second.value == key ? binding::duplicate : binding::conflict;
}
}

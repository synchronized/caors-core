// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/containers/map.h"
#include "caors/containers/string.h"
#include "caors/identity/type_id.h"

#include <cstdint>
#include <memory_resource>
#include <mutex>
#include <string_view>
#include <tuple>

namespace caors::identity::detail {

class native_identity_table {
public:
  explicit native_identity_table(std::pmr::memory_resource* resource)
      : entries_(decltype(entries_)::allocator_type{*resource}) {}

  [[nodiscard]] std::uint64_t intern(std::string_view name) {
    if (name.empty())
      CAORS_FATAL("原生身份名称为空");
    std::lock_guard lock{mutex_};
    const auto position = entries_.lower_bound(name);
    if (position != entries_.end() && position->first == name)
      return position->second;

    auto stored = entries_.emplace_hint(position, std::piecewise_construct,
                                        std::forward_as_tuple(name), std::forward_as_tuple(0));
    return stored->second = issue();
  }

  type_id acquire(native_type_slot& slot, bool shared) {
    std::lock_guard lock{mutex_};
    const auto existing = slot.id.load(std::memory_order_relaxed);
    if (existing)
      return shared && !slot.shared ? type_id{} : type_id{existing};
    const auto id = issue();
    slot.shared = shared;
    slot.id.store(id, std::memory_order_relaxed);
    return type_id{id};
  }

  type_binding bind(native_type_slot& slot, type_id id) {
    std::lock_guard lock{mutex_};
    const auto existing = slot.id.load(std::memory_order_relaxed);
    if (existing)
      return slot.shared && existing == id.value() ? type_binding::duplicate
                                                   : type_binding::conflict;
    slot.shared = true;
    slot.id.store(id.value(), std::memory_order_relaxed);
    return type_binding::added;
  }

private:
  std::uint64_t issue() {
    if (last_ == UINT64_MAX)
      CAORS_FATAL("原生身份编号已耗尽");
    return ++last_;
  }
  std::uint64_t last_{};
  std::mutex mutex_;
  containers::map<containers::string, std::uint64_t, std::less<>> entries_;
};

} // namespace caors::identity::detail

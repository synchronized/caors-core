// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/containers/map.h"
#include "caors/containers/string.h"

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

    const auto id = static_cast<std::uint64_t>(entries_.size()) + 1;
    if (!id)
      CAORS_FATAL("原生身份编号已耗尽");
    entries_.emplace_hint(position, std::piecewise_construct, std::forward_as_tuple(name),
                          std::forward_as_tuple(id));
    return id;
  }

private:
  std::mutex mutex_;
  containers::map<containers::string, std::uint64_t, std::less<>> entries_;
};

} // namespace caors::identity::detail

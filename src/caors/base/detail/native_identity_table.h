// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/base/containers.h"
#include "caors/config.h"

#include <cstdint>
#include <memory_resource>
#include <mutex>
#include <string_view>
#include <tuple>
#include <vector>

namespace caors::base::detail {

class native_identity_table {
public:
  explicit native_identity_table(std::pmr::memory_resource* resource)
      : entries_(decltype(entries_)::allocator_type{*resource}),
        names_(decltype(names_)::allocator_type{*resource}) {}

  [[nodiscard]] std::uint64_t intern(std::string_view name) {
    if (name.empty())
      CAORS_FATAL("原生身份名称为空");
    std::lock_guard lock{mutex_};
    const auto position = entries_.lower_bound(name);
    if (position != entries_.end() && position->first == name)
      return position->second;

    const auto id = static_cast<std::uint64_t>(names_.size()) + 1;
    if (!id)
      CAORS_FATAL("原生身份编号已耗尽");
    const auto inserted = entries_.emplace_hint(
        position, std::piecewise_construct, std::forward_as_tuple(name), std::forward_as_tuple(id));
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      names_.push_back(inserted->first);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      entries_.erase(inserted);
      throw;
    }
#endif
    return id;
  }

  [[nodiscard]] std::string_view find_name(std::uint64_t id) const noexcept {
    std::lock_guard lock{mutex_};
    if (id == 0 || id > names_.size())
      return {};
    return names_[static_cast<std::size_t>(id - 1)];
  }

  [[nodiscard]] std::uint64_t find_id(std::string_view key) const noexcept {
    std::lock_guard lock{mutex_};
    const auto position = entries_.find(key);
    return position == entries_.end() ? 0 : position->second;
  }

  // 节点的键永久有效，复制视图后即可释放锁，在锁外生成诊断记录。
  [[nodiscard]] std::vector<std::string_view> names() const {
    std::lock_guard lock{mutex_};
    return {names_.begin(), names_.end()};
  }

private:
  mutable std::mutex mutex_;
  base::map<base::string, std::uint64_t, std::less<>> entries_;
  base::vector<std::string_view> names_;
};

[[nodiscard]] native_identity_table& type_identity_table();

} // namespace caors::base::detail

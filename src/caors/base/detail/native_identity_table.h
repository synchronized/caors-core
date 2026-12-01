// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/base/assert.h"
#include "caors/base/containers.h"
#include "caors/base/native_identity.h"
#include "caors/config.h"

#include <bit>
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
        names_(decltype(names_)::allocator_type{*resource}),
        guids_(decltype(guids_)::allocator_type{*resource}) {}

  [[nodiscard]] native_registration insert(std::string_view key, native_identity_descriptor spec) {
    if (key.empty() || spec.size == 0 || !std::has_single_bit(spec.alignment))
      return {0, native_identity_status::invalid};
    return insert_entry(key, spec);
  }

  [[nodiscard]] std::uint64_t insert_legacy(std::string_view name) {
    if (name.empty() || name.front() == '!')
      CAORS_FATAL("原生类型的兼容名称为空或使用了保留前缀");
    const auto result = insert_entry(name, {});
    if (result.outcome != native_identity_status::ok)
      CAORS_FATAL("原生类型的兼容名称登记冲突");
    return result.id;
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
    return position == entries_.end() ? 0 : position->second.id;
  }

  // 节点的键永久有效，复制视图后即可释放锁，在锁外生成诊断记录。
  [[nodiscard]] std::vector<std::string_view> names() const {
    std::lock_guard lock{mutex_};
    return {names_.begin(), names_.end()};
  }

private:
  struct entry {
    std::uint64_t id;
    native_identity_descriptor spec;
  };

  [[nodiscard]] native_registration insert_entry(std::string_view key,
                                                 native_identity_descriptor spec) {
    std::lock_guard lock{mutex_};
    const auto position = entries_.lower_bound(key);
    if (position != entries_.end() && position->first == key) {
      if (position->second.spec != spec)
        return {0, native_identity_status::incompatible};
      return {position->second.id, native_identity_status::ok};
    }
    const bool has_guid = spec.stable != decltype(spec.stable){};
    if (has_guid && guids_.contains(spec.stable))
      return {0, native_identity_status::duplicate_guid};

    // 编号取自已发布记录数。节点和反向索引任一分配失败，均回退至登记前。
    const std::uint64_t id = static_cast<std::uint64_t>(names_.size()) + 1;
    const auto inserted =
        entries_.emplace_hint(position, std::piecewise_construct, std::forward_as_tuple(key),
                              std::forward_as_tuple(entry{id, spec}));
#if CAORS_HAS_EXCEPTIONS
    try {
#endif
      names_.push_back(inserted->first);
      if (has_guid)
        guids_.insert(spec.stable);
#if CAORS_HAS_EXCEPTIONS
    } catch (...) {
      if (names_.size() == id)
        names_.pop_back();
      entries_.erase(inserted);
      throw;
    }
#endif
    return {id, native_identity_status::ok};
  }

  mutable std::mutex mutex_;
  base::map<base::string, entry, std::less<>> entries_;
  base::vector<std::string_view> names_;
  base::set<std::array<std::uint8_t, 16>> guids_;
};

[[nodiscard]] native_identity_table& type_identity_table();

} // namespace caors::base::detail

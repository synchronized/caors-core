// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "identity.h"

#include <map>
#include <memory_resource>
#include <mutex>
#include <set>
#include <tuple>

namespace identity_probe {

class registry {
public:
  explicit registry(std::pmr::memory_resource* resource) : entries_(resource), guids_(resource) {}

  registration insert(std::string_view key, descriptor spec) {
    if (key.empty() || !spec.size || !spec.alignment)
      return {0, status::invalid};
    std::lock_guard lock(mutex_);
    const auto position = entries_.lower_bound(key);
    if (position != entries_.end() && position->first == key) {
      if (position->second.spec != spec)
        return {0, status::incompatible};
      return {position->second.id, status::ok};
    }
    const bool has_guid = spec.stable != guid{};
    if (has_guid && guids_.contains(spec.stable))
      return {0, status::duplicate_guid};

    const std::uint64_t id = entries_.size() + 1;
    const auto inserted = entries_.emplace_hint(position, std::piecewise_construct,
                                                std::forward_as_tuple(key),
                                                std::forward_as_tuple(entry{id, spec}));
    if (has_guid) {
      // 两个索引在同一把锁下发布。次索引分配失败时，键和编号也必须允许重试。
      try {
        guids_.insert(spec.stable);
      } catch (...) {
        entries_.erase(inserted);
        throw;
      }
    }
    return {id, status::ok};
  }

private:
  struct entry {
    std::uint64_t id;
    descriptor spec;
  };
  std::mutex mutex_;
  std::pmr::map<std::pmr::string, entry, std::less<>> entries_;
  std::pmr::set<guid> guids_;
};

} // namespace identity_probe

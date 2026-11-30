// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "identity.h"

#include <memory_resource>
#include <mutex>
#include <vector>

namespace identity_probe {

class registry {
public:
  explicit registry(std::pmr::memory_resource* resource) : entries_(resource) {}

  registration insert(std::string_view key, descriptor spec) {
    if (key.empty() || !spec.size || !spec.alignment)
      return {0, status::invalid};
    std::lock_guard lock(mutex_);
    bool guid_taken = false;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
      const auto& current = entries_[i];
      if (current.key == key) {
        if (current.spec != spec)
          return {0, status::incompatible};
        return {i + 1, status::ok};
      }
      guid_taken |= spec.stable != guid{} && current.spec.stable == spec.stable;
    }
    if (guid_taken)
      return {0, status::duplicate_guid};
    // 用已提交元素的下标分配 ID；分配失败时没有预占的编号或单独的 GUID 索引。
    entries_.push_back({std::string(key), spec});
    return {entries_.size(), status::ok};
  }

private:
  struct entry {
    std::string key;
    descriptor spec;
  };
  std::mutex mutex_;
  std::pmr::vector<entry> entries_;
};

} // namespace identity_probe

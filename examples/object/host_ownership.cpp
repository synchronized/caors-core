// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/tracking.h"
#include "caors/memory/unique_ptr.h"

#include <cstdint>
#include <iostream>
#include <unordered_map>

namespace {

struct player {
  explicit player(int& count) : destruction_count(count) {}
  ~player() { ++destruction_count; }
  int& destruction_count;
};

} // namespace

int main() {
  int destroyed = 0;
  caors::tracking_resource resource(&caors::get_system_memory_resource());
  std::unordered_map<std::uint64_t, caors::memory::unique_ptr<player>> players;
  constexpr std::uint64_t id = 17;
  players.emplace(id, caors::memory::make_unique<player>(&resource, destroyed));

  // 移出活动表后 ID 立即失效，节点继续拥有对象，直到宿主允许析构。
  {
    auto retired = players.extract(id);
    if (retired.empty() || !retired.mapped() || players.contains(id) || destroyed != 0) {
      return 1;
    }
  }

  std::cout << "destructions: " << destroyed << '\n';
  std::cout << "live bytes: " << resource.statistics().bytes_in_use << '\n';
  return destroyed == 1 && resource.statistics().bytes_in_use == 0 ? 0 : 1;
}

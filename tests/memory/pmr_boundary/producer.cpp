// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"

namespace pmr_probe {

std::pmr::memory_resource* fixed_resource() noexcept { return std::pmr::new_delete_resource(); }

allocated_rows make_allocated_rows(allocator<entry> storage) {
  allocated_rows result{storage};
  auto& [first, second] = result.emplace_back();
  first.assign(256, 'k');
  second.assign(512, 'v');
  return result;
}

rows make_rows(std::pmr::memory_resource& resource) {
  rows result{&resource};
  result.reserve(1);
  auto& [key, value] = result.emplace_back();
  key.assign(256, 'k');
  value.assign(512, 'v');
  return result;
}

} // namespace pmr_probe

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "boundary.h"

namespace pmr_probe {

rows make_rows(std::pmr::memory_resource& resource) {
  rows result{&resource};
  result.reserve(1);
  auto& [key, value] = result.emplace_back();
  key.assign(256, 'k');
  value.assign(512, 'v');
  return result;
}

} // namespace pmr_probe

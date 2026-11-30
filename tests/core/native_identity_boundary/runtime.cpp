// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry.h"

namespace identity_probe {

registration intern(const char* key, std::size_t length, descriptor spec) {
  static registry table(std::pmr::new_delete_resource());
  if (!key)
    return {0, status::invalid};
  return table.insert({key, length}, spec);
}

} // namespace identity_probe

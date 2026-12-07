// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/containers.h"
#include "caors/containers/slot_map.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

int main() {
  std::pmr::monotonic_buffer_resource scratch;
  using labels = caors::containers::map<int, caors::containers::string>;
  labels names{labels::allocator_type{scratch}};
  names.try_emplace(7, "player");
  if (names.at(7).get_allocator().resource() != &scratch)
    return 1;
  caors::containers::slot_map<int> slots;
  const auto first = slots.emplace(7);
  if (!slots.erase(first))
    return 1;
  const auto next = slots.emplace(9);
  const auto* entry = slots.get(next);
  return slots.get(first) == nullptr && entry && *entry == 9 ? 0 : 1;
}

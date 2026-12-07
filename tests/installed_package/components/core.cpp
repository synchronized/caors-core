// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/owned_object.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

namespace {
struct first {
  int x = 1;
};
struct view {
  int y = 2;
};
struct object : first, view {
  explicit object(int& count) : count(count) {}
  ~object() { ++count; }
  int& count;
};
} // namespace

int main() {
  int destructions = 0;
  auto owner = caors::core::make_owned_as<view, object>(destructions);
  if (!owner || owner->y != 2)
    return 1;
  owner.reset();
  return destructions == 1 ? 0 : 1;
}

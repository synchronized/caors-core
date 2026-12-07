// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/core/value/patch.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "基础组件向调用方传播了 GLM 设置"
#endif

int main() {
  using namespace caors::core;
  const value before{"start"};
  const value after{"finish"};
  const auto patch = diff(before, after, diff_limits{32});
  if (!patch)
    return 1;
  const auto output = apply_patch(before, *patch);
  return output && *output == after ? 0 : 1;
}

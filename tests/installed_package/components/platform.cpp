// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/system_info.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Platform 向调用方传播了 GLM 设置"
#endif

int main() {
  const auto size = caors::platform::page_size();
  return size && *size > 0 ? 0 : 1;
}

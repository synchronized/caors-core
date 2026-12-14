// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/platform/environment.h"
#include "caors/platform/system_info.h"

#ifdef GLM_FORCE_DEPTH_ZERO_TO_ONE
#error "Platform 向调用方传播了 GLM 设置"
#endif

int main() {
  auto invalid = caors::platform::read_environment("a=b");
  if (invalid || invalid.error() != std::errc::invalid_argument)
    return 2;
  const auto size = caors::platform::page_size();
  return size && *size > 0 ? 0 : 1;
}

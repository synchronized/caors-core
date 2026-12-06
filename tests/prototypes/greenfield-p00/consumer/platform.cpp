// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include <caors/platform/system_info.h>

int main() {
  const auto size = caors::platform::page_size();
  return size && *size > 0 ? 0 : 1;
}

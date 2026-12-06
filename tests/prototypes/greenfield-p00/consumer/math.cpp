// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/math/types.h>

int main() {
  const caors::vec3 value{1.0f, 2.0f, 3.0f};
  return value.z == 3.0f ? 0 : 1;
}

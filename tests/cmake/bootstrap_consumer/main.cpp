// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/version.h"

int main() {
  return caors::get_version() == caors::k_version ? 0 : 1;
}

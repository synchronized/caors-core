// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include <caors/core/value/value.h>

int main() {
  caors::core::value value{std::string_view{"data"}};
  return value.as_string() && *value.as_string() == "data" ? 0 : 1;
}

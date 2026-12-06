// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include <caors/base/error.h>

int main() { return caors::make_error_code(caors::errc::invalid_argument) ? 0 : 1; }

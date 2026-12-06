// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include <caors/base/type_id.h>

int main() { return caors::type_id_of<int>() ? 0 : 1; }

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "snapshot.h"

extern "C" void P00_ENTRY(snapshot* out) { *out = sample(); }

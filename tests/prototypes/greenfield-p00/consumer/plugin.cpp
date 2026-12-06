// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "snapshot.h"

extern "C"
#if defined(__ELF__)
__attribute__((visibility("default")))
#endif
void P00_ENTRY(snapshot* out) { *out = sample(); }

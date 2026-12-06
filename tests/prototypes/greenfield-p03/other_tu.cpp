// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "candidate.h"

namespace p03 {
CAORS_LOCAL id draw_from_other_tu(domain& d) { return d.query<draw_mesh>(); }
}

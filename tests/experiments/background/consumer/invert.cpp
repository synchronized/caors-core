// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

namespace probe {
bool compute(unsigned char* p, unsigned n) noexcept {
  if (p[0] == 0xff)
    return false;
  for (unsigned i = 0; i < n; ++i)
    p[i] ^= 0xff;
  return true;
}
}

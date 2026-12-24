// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

namespace probe {
bool compute(unsigned char*, unsigned) noexcept;
}
extern "C" int dispatch(unsigned char* data, unsigned size) {
  return size && size <= (1u << 20) && probe::compute(data, size);
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "operation.h"
#include <algorithm>

namespace probe {
output reverse_bytes(std::span<const unsigned char> input, unsigned limit) noexcept {
  if (input.size() > limit)
    return {};
  auto out = allocate(static_cast<unsigned>(input.size()));
  if (out.storage)
    std::reverse_copy(input.begin(), input.end(), out.storage.get());
  return out;
}
}

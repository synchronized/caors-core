// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "operation.h"
namespace probe {
output compute(std::span<const unsigned char> input, unsigned limit) noexcept {
  if (input.empty() || input.front() == 255)
    return {};
  const auto n = static_cast<unsigned>(input.size()) + (input.front() == 0 ? 1u : 0u);
  if (n > limit)
    return {};
  auto out = allocate(n);
  if (!out.storage)
    return {};
  for (unsigned i = 0; i < n; ++i)
    out.storage.get()[i] = input[i % input.size()] ^ 0xff;
  return out;
}
}

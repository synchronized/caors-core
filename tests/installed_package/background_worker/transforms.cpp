// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "transforms.h"
#include <algorithm>

namespace transforms {
caors::result<std::size_t, std::uint32_t> invert(std::span<const std::byte> input,
                                                 std::span<std::byte> out) noexcept {
  if (input.size() > out.size())
    return caors::unexpected{42u};
  std::transform(input.begin(), input.end(), out.begin(), [](auto b) { return ~b; });
  return input.size();
}
caors::result<std::size_t, std::uint32_t> reverse_bytes(std::span<const std::byte> input,
                                                        std::span<std::byte> out) noexcept {
  if (input.size() > out.size())
    return out.size() + 1;
  std::reverse_copy(input.begin(), input.end(), out.begin());
  return input.size();
}
}

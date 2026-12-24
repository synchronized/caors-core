// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "operation.h"
#include <cstdint>
#include <stb_image.h>

namespace probe {
// 本实验只接受尺寸事先已知的正方形 RGBA8 样本。
output compute(std::span<const unsigned char> input, unsigned limit) noexcept {
  int w{}, h{}, channels{};
  auto n = static_cast<int>(input.size());
  if (!stbi_info_from_memory(input.data(), n, &w, &h, &channels) || w <= 0 || w != h ||
      std::uint64_t(w) * w * 4 != limit)
    return {};
  const int expected = w;
  output value;
  value.storage = {stbi_load_from_memory(input.data(), n, &w, &h, &channels, 4), stbi_image_free};
  if (!value.storage || w != expected || h != expected)
    return {};
  value.size = limit;
  return value;
}
}

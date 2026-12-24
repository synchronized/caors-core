// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include <cstdlib>
#include <memory>
#include <span>

namespace probe {
// 操作持有独立输出，释放函数与分配器配对。空输出表示计算失败。
struct output {
  std::unique_ptr<unsigned char, void (*)(void*)> storage{nullptr, std::free};
  unsigned size{};
  std::span<const unsigned char> view() const noexcept { return {storage.get(), size}; }
  bool valid(unsigned limit) const noexcept { return storage && size && size <= limit; }
};
inline output allocate(unsigned n) noexcept {
  output out;
  out.storage.reset(static_cast<unsigned char*>(std::malloc(n)));
  if (out.storage)
    out.size = n;
  return out;
}
output compute(std::span<const unsigned char> input, unsigned limit) noexcept;
}

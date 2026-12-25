// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "mirror.h"

namespace mirror {
namespace {
// 与 transforms 同名的操作使用不同结果，用来识别串表和编号错位。
template <unsigned Value>
caors::result<std::size_t, std::uint32_t> marker(std::span<const std::byte>,
                                                 std::span<std::byte> out) noexcept {
  out.front() = std::byte{Value};
  return 1;
}
caors::result<bg::owned_bytes, std::uint32_t> empty(std::span<const std::byte>,
                                                    std::size_t) noexcept {
  return bg::owned_bytes::adopt({}, 0, 0);
}
}
constinit const module::bindings module::implementations =
    module::implement(module::bind<invert>(marker<7>), module::bind<reverse_bytes>(marker<8>),
                      module::bind<transfer>(empty));
} // namespace mirror

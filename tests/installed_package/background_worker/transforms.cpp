// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "transforms.h"
#include <algorithm>

namespace transforms {
namespace {
caors::result<std::size_t, std::uint32_t> invert_impl(std::span<const std::byte> input,
                                                      std::span<std::byte> out) noexcept {
  if (input.size() > out.size())
    return caors::unexpected{42u};
  std::transform(input.begin(), input.end(), out.begin(), [](auto b) { return ~b; });
  return input.size();
}
caors::result<std::size_t, std::uint32_t> reverse_bytes_impl(std::span<const std::byte> input,
                                                             std::span<std::byte> out) noexcept {
  if (input.size() > out.size())
    return out.size() + 1;
  std::reverse_copy(input.begin(), input.end(), out.begin());
  return input.size();
}

// 单个 Worker 串行处理。下一次调用能观察到上一次交接的原块是否已经释放。
caors::result<caors::background::owned_bytes, std::uint32_t>
transfer_impl(std::span<const std::byte> input, std::size_t limit) noexcept {
  using caors::background::owned_bytes;
  static bool live{};
  if (live)
    return caors::unexpected{99u};
  if (limit == 1)
    return caors::unexpected{43u};
  if (limit == 5)
    return owned_bytes::adopt({}, 0, 0);
  auto byte = std::make_unique<std::byte>(input.front());
  live = true;
  caors::unique_ptr<std::byte> data{byte.release(), {nullptr, [](void*, void* p) noexcept {
                                                       live = false;
                                                       delete static_cast<std::byte*>(p);
                                                     }}};
  if (limit == 4)
    return owned_bytes::adopt(std::move(data), 1, 1);
  return owned_bytes::adopt(std::move(data), 1, 1, std::array{input.back(), std::byte{7}});
}
}
constinit const module::bindings module::implementations =
    module::implement(module::bind<transfer>(transfer_impl), module::bind<invert>(invert_impl),
                      module::bind<reverse_bytes>(reverse_bytes_impl));
} // namespace transforms

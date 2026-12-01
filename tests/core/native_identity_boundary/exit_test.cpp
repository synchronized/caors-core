// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "identity.h"

#include <cstdlib>

namespace {
constexpr identity_probe::descriptor spec{4, 4, 1, {}};
constexpr std::string_view name = "!identity.exit.second";
std::uint64_t expected_id{};

void check_at_exit() {
  const auto late = identity_probe::intern_native_identity(name.data(), name.size(), spec);
  if (late.outcome != identity_probe::status::ok || late.id != expected_id)
    std::_Exit(EXIT_FAILURE);
}
} // namespace

int main() {
  // 先登记回调，再首次使用表。可执行程序在静态或共享构建下均持有 Runtime 至回调结束。
  if (std::atexit(&check_at_exit) != 0)
    return EXIT_FAILURE;
  constexpr std::string_view first = "!identity.exit.first";
  const auto initial = identity_probe::intern_native_identity(first.data(), first.size(), spec);
  const auto second = identity_probe::intern_native_identity(name.data(), name.size(), spec);
  if (initial.outcome != identity_probe::status::ok ||
      second.outcome != identity_probe::status::ok || initial.id == second.id || second.id == 0)
    return EXIT_FAILURE;
  expected_id = second.id;
  return EXIT_SUCCESS;
}

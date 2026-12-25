// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <caors/background/module_service.h>

namespace mirror {
namespace bg = caors::background;

inline constexpr bg::operation_spec invert{"invert", 128, 128};
inline constexpr bg::operation_spec reverse_bytes{"reverse_bytes", 128, 128};
inline constexpr bg::owned_operation_spec transfer{"transfer", 128, 128};
struct module final : bg::compute_module<"mirror", reverse_bytes, invert, transfer> {
  static const bindings implementations;
};
using service = bg::module_service<module>;
} // namespace mirror

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include <caors/background/module_service.h>

namespace transforms {
namespace bg = caors::background;

inline constexpr bg::operation_spec invert{"invert", 128, 128};
inline constexpr bg::operation_spec reverse_bytes{"reverse_bytes", 128, 128};
inline constexpr bg::owned_operation_spec transfer{"transfer", 128, 128};
using operations = bg::operation_list<invert, reverse_bytes, transfer>;
inline constexpr auto manifest = operations::manifest("transforms");

extern const operations::table implementations;
extern const char worker[];
inline const auto module = operations::define<implementations, worker, manifest>();
using service = bg::module_service<module>;
} // namespace transforms

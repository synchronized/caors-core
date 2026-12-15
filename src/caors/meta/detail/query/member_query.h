// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "../index/runtime_index.h"
#include "caors/meta/registry.h"

namespace caors::meta::detail {

[[nodiscard]] const runtime_index& member_index(const registry& owner) noexcept;

} // namespace caors::meta::detail

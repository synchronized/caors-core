// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/proxy.h"
#include "caors/meta/registry.h"

namespace p03::meta_test {
CAORS_META_DEF_MEM_DISPATCH(read_value, read);
using reader = caors::meta::cap::proxy::builder::add_convention<read_value, int() noexcept>::build;

using register_fn = bool (*)(caors::meta::registry&, const char*, shared_key<reader>, unsigned*);
} // namespace p03::meta_test

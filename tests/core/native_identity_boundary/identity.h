// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/identity/type_id.h"

#include <utility>

namespace identity_probe {
struct shared_value {
  int field;
};
using composite_type = std::pair<const shared_value, const volatile shared_value*>;
struct shared_keys {
  caors::identity::shared_type_key<shared_value> value;
  caors::identity::shared_type_key<composite_type> composite;
};
} // namespace identity_probe

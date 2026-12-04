// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/cap/type_capability_base.h"

namespace caors::tests::plugin_identity {
class marker_facade;
struct marker_contract {
  struct ops_type {
    int (*read)();
  };
  using facade_type = marker_facade;
};
class marker_facade final : public meta::cap::type_capability_base<marker_contract> {
  friend class caors::meta::type;
  using type_capability_base::type_capability_base;

public:
  int read() const { return binding_->ops.read(); }
};
} // namespace caors::tests::plugin_identity

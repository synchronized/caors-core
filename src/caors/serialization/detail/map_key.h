// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/data_schema.h"

namespace caors::serialization::detail {
inline bool is_map_key_schema(const schema_node& node) noexcept {
  if (auto* kind = std::get_if<value_kind>(&node))
    return is_map_key_kind(*kind);
  return std::holds_alternative<schema_enum>(node) ||
         std::holds_alternative<schema_reference>(node);
}
} // namespace caors::serialization::detail

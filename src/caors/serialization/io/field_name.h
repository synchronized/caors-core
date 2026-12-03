// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/serialization/field_schema.h"

namespace caors::serialization::detail {

[[nodiscard]] inline base::string_name serialized_field_name(const field_schema& field) noexcept {
  return field.serialized_name.empty() ? field.field_name : field.serialized_name;
}

} // namespace caors::serialization::detail

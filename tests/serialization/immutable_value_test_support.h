// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/core/value/value.h"

inline const caors::core::value* test_field_value(const caors::core::value& record,
                                                   std::string_view name) {
  const auto* field = record.find_field(name);
  return field ? &field->content : nullptr;
}

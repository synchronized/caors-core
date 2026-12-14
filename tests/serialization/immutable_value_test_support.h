// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/data/value.h"

inline const caors::value* test_field_value(const caors::value& record,
                                                   std::string_view name) {
  const auto* field = record.find_field(name);
  return field ? &field->content : nullptr;
}

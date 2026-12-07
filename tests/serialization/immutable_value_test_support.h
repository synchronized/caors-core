// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once
#include "caors/data/value.h"

inline const caors::data::value* test_field_value(const caors::data::value& record,
                                                   std::string_view name) {
  const auto* field = record.find_field(name);
  return field ? &field->content : nullptr;
}

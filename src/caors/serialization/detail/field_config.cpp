// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "internal.h"

namespace caors::serialization::detail {

base::string_name serialized_field_name(const serialization::field_schema& data) noexcept {
  return data.serialized_name.empty() ? data.field_name : data.serialized_name;
}

} // namespace caors::serialization::detail

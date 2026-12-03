// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "internal.h"

namespace caors::serialization::detail {

base::string_name serialized_field_name(const serialization::field_schema& data) noexcept {
  return data.serialized_name.empty() ? data.field_name : data.serialized_name;
}

error validate_field_for_writer(const serialization::field_schema& field,
                                serialization::format_features features) {
  if (serialization::has_feature(features, serialization::format_features::named_fields) &&
      serialized_field_name(field).empty()) {
    return {errc::invalid_field};
  }

  if (serialization::has_feature(features, serialization::format_features::numeric_fields) &&
      field.field_id == 0) {
    return {errc::invalid_field};
  }

  return {};
}

} // namespace caors::serialization::detail

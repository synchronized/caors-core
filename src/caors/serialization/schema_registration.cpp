// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/schema_registration.h"
#include "caors/serialization/error.h"

#include "detail/internal.h"

namespace caors::serialization::detail {
error prepare_registered_fields(const meta::type& owner, std::span<const field_schema> fields,
                                meta::metadata_set& annotations) {
  if (!owner || !owner.registered())
    return errc::invalid_type;
  if (!fields.empty())
    return compile_registered_fields(owner, fields, annotations);
  vector<field_schema> local;
  local.reserve(owner.property_count());
  for (std::size_t i = 0; i < owner.property_count(); ++i) {
    const auto property = owner.property_at(i);
    if (!property)
      return errc::invalid_field;
    local.emplace_back(make_field(property.name().view())).required = true;
  }
  return compile_registered_fields(owner, local, annotations);
}
} // namespace caors::serialization::detail

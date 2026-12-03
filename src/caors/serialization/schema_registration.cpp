// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/schema_registration.h"
#include "caors/meta/property.h"
#include "caors/serialization/error.h"

#include "detail/internal.h"

namespace caors::serialization::detail {
error prepare_registered_fields(const meta::type& owner, std::span<const field_schema> fields,
                                meta::metadata_set& annotations) {
  if (!owner || !owner.registered())
    return errc::invalid_type;
  for (const auto& field : fields) {
    if (!field.valid() || !owner.find_property(field.field_name, meta::member_search::include_bases))
      return errc::not_found;
  }
  return annotations.emplace<registered_fields>();
}
} // namespace caors::serialization::detail

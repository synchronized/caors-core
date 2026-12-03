// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"

#include "caors/meta/property.h"
#include "caors/meta/type.h"

#include "detail/internal.h"

namespace caors::serialization::detail {

error read_value(const serialization::context& context, const meta::type& type, void* object,
                 const core::value& value) {
  scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  serialization::field_value_reader reader{value, scratch_scope.resource()};
  return detail::deserialize(context, type, object, reader);
}

error deserialize(const serialization::context& context, const meta::type& type, void* object,
                  field_reader& reader) {
  if (!type.valid()) {
    return {errc::invalid_type};
  }

  if (object == nullptr) {
    return {errc::invalid_argument};
  }

  const auto* runtime = type.metadata().find<type_runtime_schema>();
  if (!runtime) {
    return {errc::missing_type};
  }

  error status = reader.begin_object(runtime->fields.size());
  if (status) {
    return status;
  }

  for (const serialization::detail::field_runtime_schema& runtime_field : runtime->fields) {
    const serialization::field_schema& field = runtime_field.schema;
    if (field.skipped || !serialization::detail::field_visible_in_context(field, context)) {
      continue;
    }

    if (!runtime_field.valid()) {
      return {errc::not_found};
    }

    serialization::context nested_context{};
    if (const error nested_status = context.enter_nested_field_value(
            nested_context, runtime_field.property.get_owner_type(), field.field_name,
            runtime_field.declared_type);
        nested_status) {
      return nested_status;
    }

    const bool required = field.required;
    status = read_field(reader, object, runtime_field, nested_context, required);
    if (status) {
      return status;
    }
  }

  return reader.end_object();
}

} // namespace caors::serialization::detail

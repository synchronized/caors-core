// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"

#include "caors/meta/property.h"
#include "caors/meta/type.h"

#include "detail/internal.h"

namespace caors::serialization::detail {

namespace {
error apply_schema_migration_tree(const serialization::context& context, const meta::type& type,
                                  variant& value, const schema_path& path);

error apply_schema_migration_to_nested_value(const serialization::context& context,
                                             meta::type value_type, variant& value,
                                             const schema_path& path) {
  if (const error status = schema_check_path_depth(context, path); status) {
    return status;
  }

  value_type = schema_unwrap_inline_indirect_type(value_type);
  if (value_type.kind() == meta::type_kind::sequence || value_type.kind() == meta::type_kind::set) {
    const meta::type element_type = schema_unwrap_inline_indirect_type(value_type.get_value_type());
    variant::array_type* elements = value.try_mutable_array();
    if (elements == nullptr || !serialization::contains(element_type)) {
      return {};
    }

    for (std::size_t index = 0; index < elements->size(); ++index) {
      schema_path element_path =
          append_schema_index_path(path, schema_path_segment_kind::element, index);
      if (const error status =
              apply_schema_migration_tree(context, element_type, (*elements)[index], element_path);
          status) {
        return status;
      }
    }

    return {};
  }

  if (value_type.kind() == meta::type_kind::associative) {
    const meta::type mapped_type = schema_unwrap_inline_indirect_type(value_type.get_value_type());
    variant::dictionary_type* entries = value.try_mutable_dictionary();
    if (entries == nullptr || !serialization::contains(mapped_type)) {
      return {};
    }

    for (std::size_t index = 0; index < entries->size(); ++index) {
      schema_path mapped_path =
          append_schema_index_path(path, schema_path_segment_kind::dictionary_value, index);
      if (const error status = apply_schema_migration_tree(context, mapped_type,
                                                           (*entries)[index].value, mapped_path);
          status) {
        return status;
      }
    }

    return {};
  }

  if (!value.is_object() || !serialization::contains(value_type)) {
    return {};
  }

  return apply_schema_migration_tree(context, value_type, value, path);
}

error apply_schema_migration_tree(const serialization::context& context, const meta::type& type,
                                  variant& value, const schema_path& path) {
  const serialization::schema_migration_ops* migration = context.effective_schema_migration();
  if (migration == nullptr || !migration->valid() || !value.is_object()) {
    return {};
  }

  const serialization::schema_migration_request request{
      type,
      &path,
      context.effective_schema_source_version(),
      context.effective_schema_version(),
  };
  if (const error status = (*migration)(request, value); status) {
    return status;
  }

  const serialization::schema_view schema_view =
      type.get_capability<serialization::schema_capability>();
  const serialization::type_schema* schema = schema_view.raw();
  if (schema == nullptr || !schema_view.valid()) {
    return {};
  }

  variant::object_type* members = value.try_mutable_object();
  if (members == nullptr) {
    return {};
  }

  for (meta::variant_member& member : *members) {
    const serialization::field_schema* field = find_schema_member_field(*schema, member);
    if (field == nullptr) {
      continue;
    }

    const meta::type field_type = schema_field_type(type, *field);
    schema_path nested_path = append_schema_member_path(path, member);
    if (const error status =
            apply_schema_migration_to_nested_value(context, field_type, member.value, nested_path);
        status) {
      return status;
    }
  }

  return {};
}

} // namespace

error apply_schema_migration(const serialization::context& context, const meta::type& type,
                             variant& value) {
  scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  const schema_path root{allocator<schema_path_segment>{scratch_scope.resource()}};
  return apply_schema_migration_tree(context, type, value, root);
}

error deserialize(const serialization::context& context, const meta::type& type, void* object,
                  reader& reader) {
  if (!type.valid()) {
    return {errc::invalid_type};
  }

  if (object == nullptr) {
    return {errc::invalid_argument};
  }

  const serialization::schema_view schema_view =
      type.get_capability<serialization::schema_capability>();
  const serialization::type_schema* schema = schema_view.raw();
  if (schema == nullptr) {
    return {errc::missing_type};
  }

  if (!schema_view.valid()) {
    return {errc::invalid_type};
  }
  const serialization::detail::type_runtime_schema* runtime =
      serialization::detail::runtime_schema(*schema);
  if (runtime == nullptr || runtime->fields.size() != schema->fields.size()) {
    return {errc::invalid_type};
  }

  error status = reader.begin_object(*schema);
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

    if (schema->has_explicit_fields) {
      status = serialization::detail::read_configured_field(reader, object, runtime_field,
                                                            nested_context);
    } else if (nested_context.config.schema.missing_fields !=
               serialization::missing_field_policy::reject) {
      status = serialization::detail::read_missing_tolerant_field(reader, object, runtime_field,
                                                                  nested_context);
    } else {
      status = serialization::detail::read_field(reader, object, runtime_field, nested_context);
    }
    if (status) {
      return status;
    }
  }

  return reader.end_object();
}

} // namespace caors::serialization::detail

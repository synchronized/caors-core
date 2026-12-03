// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "caors/serialization/operations.h"

#include "caors/meta/property.h"
#include "caors/meta/type.h"

#include "detail/internal.h"

namespace caors::serialization::detail {

namespace {

[[nodiscard]] bool schema_member_matches_field(const core::record_field& member,
                                               const serialization::field_schema& field) noexcept {
  const base::string_name name = serialized_field_name(field);
  if (!name.empty() && member.name == name) {
    return true;
  }

  return !field.legacy_serialized_name.empty() && member.name == field.legacy_serialized_name;
}

[[nodiscard]] const field_runtime_schema*
find_schema_member_field(const type_runtime_schema& schema,
                         const core::record_field& member) noexcept {
  for (const auto& field : schema.fields) {
    if (schema_member_matches_field(member, field.schema)) {
      return &field;
    }
  }

  return nullptr;
}

[[nodiscard]] schema_path append_schema_member_path(const schema_path& path,
                                                    const core::record_field& member) {
  schema_path nested = path;
  nested.push_back(schema_path_segment{
      schema_path_segment_kind::member,
      string_name{member.name},
      0,
      0,
  });
  return nested;
}

[[nodiscard]] schema_path append_schema_index_path(const schema_path& path,
                                                   schema_path_segment_kind kind,
                                                   std::size_t index) {
  schema_path nested = path;
  nested.push_back(schema_path_segment{
      kind,
      {},
      0,
      index,
  });
  return nested;
}

[[nodiscard]] meta::type schema_unwrap_inline_indirect_type(meta::type type) {
  for (std::uint32_t depth = 0; type && depth < 64; ++depth) {
    const meta::type_kind kind = type.kind();
    if ((kind != meta::type_kind::raw_pointer && kind != meta::type_kind::wrapper) ||
        type.wrapper() != meta::wrapper_semantics::inline_value) {
      break;
    }

    type = type.get_value_type();
  }

  return type;
}

[[nodiscard]] error schema_check_path_depth(const serialization::context& context,
                                            const schema_path& path) noexcept {
  return context.config.limits.max_depth != 0 && path.size() >= context.config.limits.max_depth
             ? error{errc::recursion_limit}
             : error{};
}

[[nodiscard]] error apply_unknown_field_policy_tree(const serialization::context& context,
                                                    const meta::type& type,
                                                    const core::value& value,
                                                    const schema_path& path);

[[nodiscard]] error
apply_unknown_field_policy_to_nested_value(const serialization::context& context,
                                           meta::type value_type, const core::value& value,
                                           const schema_path& path) {
  if (const error status = schema_check_path_depth(context, path); status) {
    return status;
  }

  value_type = schema_unwrap_inline_indirect_type(value_type);
  if (value_type.kind() == meta::type_kind::sequence || value_type.kind() == meta::type_kind::set) {
    const meta::type element_type = schema_unwrap_inline_indirect_type(value_type.get_value_type());
    const core::value_sequence* elements = value.as_sequence();
    if (elements == nullptr || !serialization::contains(element_type)) {
      return {};
    }

    for (std::size_t index = 0; index < elements->elements.size(); ++index) {
      schema_path element_path =
          append_schema_index_path(path, schema_path_segment_kind::element, index);
      if (const error status = apply_unknown_field_policy_tree(
              context, element_type, elements->elements[index].content, element_path);
          status) {
        return status;
      }
    }

    return {};
  }

  if (value_type.kind() == meta::type_kind::associative) {
    const meta::type mapped_type = schema_unwrap_inline_indirect_type(value_type.get_value_type());
    const core::value_map* entries = value.as_map();
    if (entries == nullptr || !serialization::contains(mapped_type)) {
      return {};
    }

    for (std::size_t index = 0; index < entries->entries.size(); ++index) {
      schema_path mapped_path =
          append_schema_index_path(path, schema_path_segment_kind::dictionary_value, index);
      if (const error status = apply_unknown_field_policy_tree(
              context, mapped_type, entries->entries[index].content, mapped_path);
          status) {
        return status;
      }
    }

    return {};
  }

  if (!value.as_record() || !serialization::contains(value_type)) {
    return {};
  }

  return apply_unknown_field_policy_tree(context, value_type, value, path);
}

[[nodiscard]] error apply_unknown_field_policy(const serialization::context& context,
                                               const meta::type& type, const core::value& value) {
  scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  const schema_path root{allocator<schema_path_segment>{scratch_scope.resource()}};
  return apply_unknown_field_policy_tree(context, type, value, root);
}

[[nodiscard]] error apply_unknown_field_policy_tree(const serialization::context& context,
                                                    const meta::type& type,
                                                    const core::value& value,
                                                    const schema_path& path) {
  if (context.config.schema.unknown_fields == unknown_field_policy::ignore || !value.as_record()) {
    return {};
  }

  const serialization::schema_view schema_view = serialization::find_schema(type);
  const serialization::type_schema* schema = schema_view.raw();
  if (schema == nullptr) {
    return {errc::missing_type};
  }

  const auto* runtime = runtime_schema(*schema);
  if (!runtime || runtime->fields.size() != schema->fields.size()) {
    return {errc::invalid_type};
  }

  for (const core::record_field& member : value.as_record()->fields) {
    const auto* field = find_schema_member_field(*runtime, member);
    if (field != nullptr) {
      const meta::type field_type = field->property.get_type();
      schema_path nested_path = append_schema_member_path(path, member);
      if (const error status = apply_unknown_field_policy_to_nested_value(
              context, field_type, member.content, nested_path);
          status) {
        return status;
      }
      continue;
    }

    switch (context.config.schema.unknown_fields) {
    case unknown_field_policy::ignore:
      break;
    case unknown_field_policy::preserve:
      if (context.state.schema.preserved_unknown_fields != nullptr) {
        context.state.schema.preserved_unknown_fields->push_back(member);
      }
      if (context.state.schema.preserved_unknown_field_entries != nullptr) {
        schema_path preserved_path{
            path.begin(),
            path.end(),
            allocator<schema_path_segment>{context.effective_result_resource()},
        };
        context.state.schema.preserved_unknown_field_entries->push_back(preserved_unknown_field{
            std::move(preserved_path),
            type,
            member,
        });
      }
      break;
    case unknown_field_policy::reject:
      return {errc::invalid_field};
    }
  }

  return {};
}

} // namespace

error read_value(const serialization::context& context, const meta::type& type, void* object,
                 const core::value& value) {
  if (context.config.schema.unknown_fields != unknown_field_policy::ignore && value.as_record()) {
    if (const error status = apply_unknown_field_policy(context, type, value); status) {
      return status;
    }
  }

  scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  serialization::value_reader reader{value, scratch_scope.resource()};
  return detail::deserialize(context, type, object, reader);
}

error deserialize(const serialization::context& context, const meta::type& type, void* object,
                  reader& reader) {
  if (!type.valid()) {
    return {errc::invalid_type};
  }

  if (object == nullptr) {
    return {errc::invalid_argument};
  }

  const serialization::schema_view schema_view = serialization::find_schema(type);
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

  error status = reader.begin_object(schema->fields.size());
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

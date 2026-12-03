// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_SERIALIZATION_DETAIL_INTERNAL_H_
#define CAORS_SERIALIZATION_DETAIL_INTERNAL_H_

#include "caors/serialization.h"

#include "caors/meta/property.h"
#include "caors/meta/property_accessor.h"

namespace caors::serialization::detail {

/** @brief 序列化内部按字段 schema 和 meta type 编译出的运行期字段信息。 */
struct field_runtime_schema {
  serialization::field_schema schema{};
  meta::property property{};
  meta::property_accessor accessor{};
  meta::type owner_type{};
  meta::type declared_type{};
  meta::type value_type{};
  const serialization::codec_ops* codec_operations = nullptr;
  bool uses_direct_value = false;
  bool uses_inline_indirect_value = false;

  [[nodiscard]] bool valid() const noexcept { return schema.valid() && property.valid(); }
};

/** @brief 已注册类型 schema 的内部字段调度缓存。 */
struct type_runtime_schema {
  vector<field_runtime_schema> fields{};
};

[[nodiscard]] error compile_registered_fields(const meta::type&, std::span<const field_schema>,
                                              meta::metadata_set&);
[[nodiscard]] base::string_name
serialized_field_name(const serialization::field_schema& data) noexcept;
[[nodiscard]] bool field_visible_in_context(const serialization::field_schema& field,
                                            const serialization::context& context) noexcept;
[[nodiscard]] error validate_field_for_writer(const serialization::field_schema& field,
                                              serialization::format_features features);
[[nodiscard]] error validate_field_for_reader(const serialization::field_schema& field,
                                              serialization::format_features features);
[[nodiscard]] bool try_write_scalar_value(field_writer& writer, const any_ref& data,
                                          const meta::cap::scalar_ops& ops);
[[nodiscard]] value_result make_scalar_value(const any_ref& data, const meta::cap::scalar_ops& ops);
[[nodiscard]] error read_scalar_value(field_reader& reader, const any_ref& target,
                                      const serialization::context& context,
                                      const meta::cap::scalar_ops& ops);
[[nodiscard]] any_ref get_field_ref(const field_runtime_schema& field_schema, const void* object);
[[nodiscard]] any_ref get_field_ref(const field_runtime_schema& field_schema, void* object);
[[nodiscard]] value_result make_serialized_value(const any& data);
[[nodiscard]] value_result make_serialized_value(const any_ref& value,
                                                 const serialization::context& context);
[[nodiscard]] value_result make_serialized_value(const any_ref& value,
                                                 const serialization::context& context,
                                                 const field_runtime_schema* field);
[[nodiscard]] value_result parse_json_value(std::string_view text, json_options options,
                                            memory::memory_resource* scratch_resource = nullptr);
[[nodiscard]] error write_serialized_value(field_writer& writer, const any_ref& value,
                                           const serialization::context& context);
[[nodiscard]] error write_serialized_value(field_writer& writer, const any_ref& value,
                                           const serialization::context& context,
                                           const field_runtime_schema* field);
[[nodiscard]] error read_serialized_value(field_reader& reader, const any_ref& target,
                                          const serialization::context& context);
[[nodiscard]] error read_serialized_value(field_reader& reader, const any_ref& target,
                                          const serialization::context& context,
                                          const field_runtime_schema* field);
[[nodiscard]] error write_field(field_writer& writer, const void* object,
                                const field_runtime_schema& field_schema,
                                const serialization::context& context);
[[nodiscard]] error read_field(field_reader& reader, void* object,
                               const field_runtime_schema& field_schema,
                               const serialization::context& context, bool required);
} // namespace caors::serialization::detail

#endif

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "helpers.h"

#include "caors/meta/detail/call_guard.h"
#include "caors/meta/detail/property_access.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/property_constraints.h"
#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/meta/value.h"
#include "caors/meta/value/view_factory.h"
#include "caors/serialization/codec_ops.h"

namespace caors::serialization::detail {

namespace {

// 仅旧上下文的 DOM 结果需要还原物理字段；Codec 本身返回独立的不可变值。
variant_result legacy_codec_value(const core::value& value, const serialization::context& context) {
  auto* resource = context.effective_result_resource();
  using enum core::value_kind;
  switch (value.kind()) {
  case null:
    return variant::null(resource);
  case boolean:
    return variant::from(*value.get_if<bool>(), resource);
  case int64:
    return variant::from(*value.get_if<std::int64_t>(), resource);
  case uint64:
    return variant::from(*value.get_if<std::uint64_t>(), resource);
  case float32:
    return variant::from(static_cast<double>(*value.get_if<float>()), resource);
  case float64:
    return variant::from(*value.get_if<double>(), resource);
  case string:
    return variant::from(std::string_view{*value.as_string()}, resource);
  case record:
  case sequence:
  case map:
    break;
  default:
    return unexpected{error{errc::unsupported}};
  }
  serialization::context child{};
  if (auto status = context.enter_nested_value(child))
    return unexpected{status};
  if (const auto* fields = value.as_record()) {
    if (fields->type)
      return unexpected{error{errc::unsupported}};
    variant::object_type members{variant::object_type::allocator_type{resource}};
    members.reserve(fields->fields.size());
    for (const auto& field : fields->fields) {
      auto item = legacy_codec_value(field.content, child);
      if (!item)
        return item;
      members.push_back({base::string_name{field.name}, 0, std::move(*item)});
    }
    return variant::object(std::move(members));
  }
  if (const auto* list = value.as_sequence()) {
    if (list->mode != core::sequence_mode::positional)
      return unexpected{error{errc::unsupported}};
    variant::array_type items{variant::array_type::allocator_type{resource}};
    items.reserve(list->elements.size());
    for (const auto& element : list->elements) {
      auto item = legacy_codec_value(element.content, child);
      if (!item)
        return item;
      items.push_back(std::move(*item));
    }
    return variant::array(std::move(items));
  }
  variant::dictionary_type entries{variant::dictionary_type::allocator_type{resource}};
  entries.reserve(value.as_map()->entries.size());
  for (const auto& entry : value.as_map()->entries) {
    auto key = legacy_codec_value(entry.key, child);
    if (!key)
      return key;
    auto item = legacy_codec_value(entry.content, child);
    if (!item)
      return item;
    entries.push_back({std::move(*key), std::move(*item)});
  }
  return variant::dictionary(std::move(entries));
}

// 旧位置 Codec 可嵌套由 context 选择的自定义类型。进入逻辑模型时检查记录名和映射键。
result<core::value> import_legacy_value(const variant& source) {
  switch (source.kind()) {
  case meta::variant_kind::null:
    return core::value{};
  case meta::variant_kind::boolean:
    return core::value{source.as_bool()};
  case meta::variant_kind::signed_integer:
    return core::value{source.as_i64()};
  case meta::variant_kind::unsigned_integer:
    return core::value{source.as_u64()};
  case meta::variant_kind::floating:
    return core::value{source.as_f64()};
  case meta::variant_kind::string:
    return core::value{std::string_view{source.as_string()}};
  case meta::variant_kind::array: {
    base::vector<core::sequence_element> items;
    items.reserve(source.as_array().size());
    for (const auto& element : source.as_array()) {
      auto item = import_legacy_value(element);
      if (!item)
        return item;
      items.push_back({{}, std::move(*item)});
    }
    return core::value::sequence(core::sequence_mode::positional, items);
  }
  case meta::variant_kind::object: {
    base::vector<core::record_field> fields;
    fields.reserve(source.as_object().size());
    for (const auto& member : source.as_object()) {
      auto item = import_legacy_value(member.value);
      if (!item)
        return item;
      fields.push_back({base::string{member.name.view()}, std::move(*item)});
    }
    return core::value::record({}, fields);
  }
  case meta::variant_kind::dictionary: {
    base::vector<core::map_entry> entries;
    entries.reserve(source.as_dictionary().size());
    for (const auto& entry : source.as_dictionary()) {
      auto key = import_legacy_value(entry.key);
      if (!key)
        return key;
      auto item = import_legacy_value(entry.value);
      if (!item)
        return item;
      entries.push_back({std::move(*key), std::move(*item)});
    }
    return core::value::map(entries);
  }
  }
  return unexpected{error{errc::unsupported}};
}

variant_result capture_legacy_codec(const codec_view& codec,
                                    const serialization::context& context) {
  auto captured = codec.make_value(context);
  if (!captured)
    return unexpected{captured.error()};
  return legacy_codec_value(*captured, context);
}

// 旧 pair/tuple 的位置格式只接受所选上下文显式登记的 Codec。
[[nodiscard]] codec_view registered_codec(const serialization::context& context,
                                          const any_ref& host, bool* uses_positional = nullptr) {
  const auto owner = meta::find(context.effective_type_context(), host.get_type().id());
  const meta::detail::layer_call_guard guard{owner};
  const auto* record = guard ? meta::detail::type_access::registered_data_of(owner) : nullptr;
  const auto* ops = record ? static_cast<const codec_ops*>(
                                 record->find_capability(meta::capability_key_of<codec_ops>()))
                           : nullptr;
  if (uses_positional)
    *uses_positional = ops && ops->make_value_ref == positional_codec().make_value_ref;
  return {owner, ops, host};
}

[[nodiscard]] bool metadata_to_value(const meta::metadata_value& source, meta::value& target) {
  if (source.kind() == core::value_kind::null) {
    target = meta::value::null();
    return true;
  }
  if (const bool* value = source.get_if<bool>()) {
    target = meta::value{*value};
    return true;
  }
  if (const std::int64_t* value = source.get_if<std::int64_t>()) {
    target = meta::value{*value};
    return true;
  }
  if (const std::uint64_t* value = source.get_if<std::uint64_t>()) {
    target = meta::value{*value};
    return true;
  }
  if (const float* value = source.get_if<float>()) {
    target = meta::value{*value};
    return true;
  }
  if (const double* value = source.get_if<double>()) {
    target = meta::value{*value};
    return true;
  }
  if (const core::string* value = source.as_string()) {
    target = meta::value{*value};
    return true;
  }

  return false;
}

[[nodiscard]] error apply_field_default(const field_runtime_schema& field_schema, void* object) {
  const meta::property& field = field_schema.property;
  const auto* default_value = field.metadata().find<meta::property_default>();
  if (default_value == nullptr) {
    return {};
  }

  meta::value value{};
  if (!metadata_to_value(default_value->value, value)) {
    return {errc::unsupported};
  }

  const auto instance =
      meta::detail::any_ref_access::from_erased(field_schema.owner_type, object, true);
  return field.try_set_value(instance, value) ? error{} : error{errc::invalid_field};
}

[[nodiscard]] const serialization::codec_ops* cached_codec_ops(const field_runtime_schema* field,
                                                               const meta::type& type) noexcept {
  return field != nullptr ? field->codec_operations : type.get_raw_ops<serialization::codec_ops>();
}

[[nodiscard]] variant_result
make_value_or_object_serialized_value(const any_ref& value, const serialization::context& context,
                                      const field_runtime_schema* field) {
  const meta::type type = value.get_type();
  const meta::type& operations_type = field != nullptr ? field->declared_type : type;
  const meta::detail::layer_call_guard guard{operations_type};
  if (!guard) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }
  const serialization::codec_ops* codec = cached_codec_ops(field, type);
  if (codec && codec->can_make_value()) {
    return capture_legacy_codec(codec_view{operations_type, codec, value}, context);
  }

  const meta::type nested_type = meta::find(context.effective_type_context(), type.id());
  const meta::type& scalar_type = nested_type ? nested_type : type;
  const meta::detail::layer_call_guard scalar_guard{scalar_type};
  if (!scalar_guard)
    return caors::unexpected{caors::error{errc::unsupported}};
  if (const auto* scalar = meta::detail::selected_binding<meta::cap::scalar>(scalar_type))
    return make_scalar_value(value, scalar->ops);

  if (serialization::contains(nested_type)) {
    return to_serialization_value(context, nested_type, value.data());
  }

  return caors::unexpected{caors::error{errc::unsupported}};
}

[[nodiscard]] error write_value_or_object_serialized_value(writer& writer, const any_ref& value,
                                                           const serialization::context& context,
                                                           const field_runtime_schema* field) {
  const meta::type type = value.get_type();
  const meta::type& operations_type = field != nullptr ? field->declared_type : type;
  const meta::detail::layer_call_guard guard{operations_type};
  if (!guard) {
    return {errc::unsupported};
  }
  const serialization::codec_ops* codec = cached_codec_ops(field, type);
  if (codec && codec->can_write()) {
    return codec_view{operations_type, codec, value}.write(context, writer);
  }

  const meta::type nested_type = meta::find(context.effective_type_context(), type.id());
  const meta::type& scalar_type = nested_type ? nested_type : type;
  const meta::detail::layer_call_guard scalar_guard{scalar_type};
  if (!scalar_guard)
    return error{errc::unsupported};
  if (const auto* scalar = meta::detail::selected_binding<meta::cap::scalar>(scalar_type))
    return try_write_scalar_value(writer, value, scalar->ops) ? error{} : error{errc::unsupported};

  if (serialization::contains(nested_type)) {
    return serialize(context, nested_type, value.data(), writer);
  }

  return {errc::unsupported};
}

[[nodiscard]] error read_value_or_object_serialized_value(reader& reader, const any_ref& target,
                                                          const serialization::context& context,
                                                          const field_runtime_schema* field) {
  const meta::type type = target.get_type();
  const meta::type& operations_type = field != nullptr ? field->declared_type : type;
  const meta::detail::layer_call_guard guard{operations_type};
  if (!guard) {
    return {errc::unsupported};
  }
  const serialization::codec_ops* codec = cached_codec_ops(field, type);
  if (codec && codec->can_read()) {
    return codec_view{operations_type, codec, target}.read(context, reader);
  }

  const meta::type nested_type = meta::find(context.effective_type_context(), type.id());
  const meta::type& scalar_type = nested_type ? nested_type : type;
  const meta::detail::layer_call_guard scalar_guard{scalar_type};
  if (!scalar_guard)
    return error{errc::unsupported};
  if (const auto* scalar = meta::detail::selected_binding<meta::cap::scalar>(scalar_type))
    return read_scalar_value(reader, target, context, scalar->ops);

  if (serialization::contains(nested_type)) {
    return deserialize(context, nested_type, target.mutable_data(), reader);
  }

  return {errc::unsupported};
}

} // namespace

field_runtime_schema compile_field_schema(const meta::type& owner_type,
                                          const serialization::field_schema& field) {
  field_runtime_schema result{};
  result.schema = field;
  const meta::property property =
      owner_type.find_property(field.field_name, meta::member_search::include_bases);
  if (!property) {
    return result;
  }

  // 缓存归 schema 所在注册层持有，类型保留注册表身份，避免反向持有同一层。
  const auto declaring = property.get_owner_type();
  const auto* registry = meta::detail::type_access::registry_of(owner_type);
  result.owner_type =
      meta::detail::type_access::make(registry, meta::detail::type_access::data_of(owner_type));
  result.property = meta::detail::property_access::make(
      meta::detail::property_access::data_of(property), {},
      meta::detail::type_access::make(registry, meta::detail::type_access::data_of(declaring)));
  // 偏移访问器接收声明类型的地址，继承字段交由描述符调整基类地址。
  if (declaring.same_context_type(owner_type))
    result.accessor = meta::compile_property_accessor(result.property);
  result.declared_type = result.property.get_type();
  // 提交前编译时，自引用属性在 registry 中只能查到静态后备记录。
  if (result.declared_type.id() == owner_type.id())
    result.declared_type = result.owner_type;
  result.value_type = result.declared_type.get_value_type();
  if (result.value_type.id() == owner_type.id())
    result.value_type = result.owner_type;
  result.codec_operations =
      result.declared_type ? result.declared_type.get_raw_ops<serialization::codec_ops>() : nullptr;

  const meta::type_kind kind = result.property.kind();
  result.uses_inline_indirect_value =
      (kind == meta::type_kind::raw_pointer || kind == meta::type_kind::wrapper) &&
      result.property.wrapper_semantics() == meta::wrapper_semantics::inline_value;
  result.uses_direct_value = result.codec_operations != nullptr || kind == meta::type_kind::value ||
                             kind == meta::type_kind::enumeration ||
                             kind == meta::type_kind::sequence || kind == meta::type_kind::set ||
                             kind == meta::type_kind::associative ||
                             kind == meta::type_kind::pair || kind == meta::type_kind::tuple ||
                             kind == meta::type_kind::variant;
  return result;
}

error compile_type_schema(const meta::type& owner_type, serialization::type_schema& schema) {
  auto runtime = std::make_shared<type_runtime_schema>();
  runtime->fields.reserve(schema.fields.size());
  for (const serialization::field_schema& field : schema.fields) {
    field_runtime_schema compiled = compile_field_schema(owner_type, field);
    if (!compiled.valid()) {
      return {errc::not_found};
    }
    runtime->fields.push_back(std::move(compiled));
  }

  type_schema_access::set_runtime(schema, std::move(runtime));
  return {};
}

const type_runtime_schema* runtime_schema(const serialization::type_schema& schema) noexcept {
  return type_schema_access::runtime(schema);
}

any_ref get_field_ref(const field_runtime_schema& field_schema, const void* object) {
  if (field_schema.accessor) {
    return field_schema.accessor.get_ref(object);
  }

  const auto instance =
      meta::detail::any_ref_access::from_erased(field_schema.owner_type, object, false);
  return field_schema.property.get_ref(instance);
}

any_ref get_field_ref(const field_runtime_schema& field_schema, void* object) {
  if (field_schema.accessor) {
    return field_schema.accessor.get_ref(object);
  }

  const auto instance =
      meta::detail::any_ref_access::from_erased(field_schema.owner_type, object, true);
  return field_schema.property.get_ref(instance);
}

variant_result make_serialized_value(const any& data) {
  if (!data.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  return make_serialized_value(data.ref(), serialization::context{});
}

variant_result make_serialized_value(const any_ref& value, const serialization::context& context) {
  return make_serialized_value(value, context, nullptr);
}

variant_result make_serialized_value(const any_ref& value, const serialization::context& context,
                                     const field_runtime_schema* field) {
  if (!value.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  switch (value.get_type().kind()) {
  case meta::type_kind::value:
    return make_value_or_object_serialized_value(value, context, field);

  case meta::type_kind::enumeration:
    return make_enum_value(value);

  case meta::type_kind::raw_pointer:
  case meta::type_kind::wrapper:
    if (!type_uses_inline_indirect_value(value)) {
      return make_value_or_object_serialized_value(value, context, field);
    }

    return make_inline_value(value, context);

  case meta::type_kind::sequence: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return caors::unexpected{caors::error{errc::unsupported}};
    auto sequence = value.capability<meta::cap::sequence>();
    return sequence ? make_sequence_value(*sequence, context)
                    : caors::unexpected{caors::error{errc::unsupported}};
  }

  case meta::type_kind::set: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return caors::unexpected{caors::error{errc::unsupported}};
    auto set = value.capability<meta::cap::set>();
    return set ? make_set_value(*set, context) : caors::unexpected{caors::error{errc::unsupported}};
  }

  case meta::type_kind::associative: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return caors::unexpected{caors::error{errc::unsupported}};
    auto associative = value.capability<meta::cap::associative>();
    return associative ? make_associative_value(*associative, context)
                       : caors::unexpected{caors::error{errc::unsupported}};
  }

  case meta::type_kind::pair:
  case meta::type_kind::tuple: {
    bool uses_positional = false;
    const auto codec = registered_codec(context, value, &uses_positional);
    if (uses_positional) {
      const meta::detail::layer_call_guard guard{codec.get_type()};
      if (!guard || !codec)
        return unexpected{error{errc::unsupported}};
      // 旧 DOM 可携带数字字段和复合键，直接保留嵌套值的物理表示。
      return value.get_type().kind() == meta::type_kind::pair
                 ? make_pair_value(meta::make_pair_view(value), context)
                 : make_tuple_value(meta::make_tuple_view(value), context);
    }
    return capture_legacy_codec(codec, context);
  }

  case meta::type_kind::variant: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return caors::unexpected{caors::error{errc::unsupported}};
    auto variant = value.capability<meta::cap::variant>();
    return variant ? make_variant_value(*variant, context)
                   : caors::unexpected{caors::error{errc::unsupported}};
  }
  }

  return caors::unexpected{caors::error{errc::unsupported}};
}

error write_serialized_value(writer& writer, const any_ref& value,
                             const serialization::context& context) {
  return write_serialized_value(writer, value, context, nullptr);
}

error write_serialized_value(writer& writer, const any_ref& value,
                             const serialization::context& context,
                             const field_runtime_schema* field) {
  if (!value.valid()) {
    return {errc::unsupported};
  }

  switch (value.get_type().kind()) {
  case meta::type_kind::value:
    return write_value_or_object_serialized_value(writer, value, context, field);

  case meta::type_kind::enumeration:
    return write_enum_value(writer, value);

  case meta::type_kind::raw_pointer:
  case meta::type_kind::wrapper:
    if (!type_uses_inline_indirect_value(value)) {
      return write_value_or_object_serialized_value(writer, value, context, field);
    }

    return write_inline_value(writer, value, context);

  case meta::type_kind::sequence: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return errc::unsupported;
    auto sequence = value.capability<meta::cap::sequence>();
    return sequence ? write_sequence_value(writer, *sequence, context) : error{errc::unsupported};
  }

  case meta::type_kind::set: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return errc::unsupported;
    auto set = value.capability<meta::cap::set>();
    return set ? write_set_value(writer, *set, context) : error{errc::unsupported};
  }

  case meta::type_kind::associative: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return errc::unsupported;
    auto associative = value.capability<meta::cap::associative>();
    return associative ? write_associative_value(writer, *associative, context)
                       : error{errc::unsupported};
  }

  case meta::type_kind::pair:
  case meta::type_kind::tuple: {
    return registered_codec(context, value).write(context, writer);
  }

  case meta::type_kind::variant: {
    const meta::detail::layer_call_guard guard{value.get_type()};
    if (!guard)
      return error{errc::unsupported};
    auto variant = value.capability<meta::cap::variant>();
    return variant ? write_variant_value(writer, *variant, context) : error{errc::unsupported};
  }
  }

  return {errc::unsupported};
}

error read_serialized_value(reader& reader, const any_ref& target,
                            const serialization::context& context) {
  return read_serialized_value(reader, target, context, nullptr);
}

error read_serialized_value(reader& reader, const any_ref& target,
                            const serialization::context& context,
                            const field_runtime_schema* field) {
  if (!target.valid() || !target.writable() || target.mutable_data() == nullptr) {
    return {errc::invalid_field};
  }

  switch (target.get_type().kind()) {
  case meta::type_kind::value:
    return read_value_or_object_serialized_value(reader, target, context, field);

  case meta::type_kind::enumeration:
    return read_enum_value(reader, target);

  case meta::type_kind::raw_pointer:
  case meta::type_kind::wrapper:
    if (!type_uses_inline_indirect_value(target)) {
      return read_value_or_object_serialized_value(reader, target, context, field);
    }

    return read_inline_value(reader, target, context);

  case meta::type_kind::sequence:
    return read_sequence_value(reader, target, context);

  case meta::type_kind::set:
    return read_set_value(reader, target, context);

  case meta::type_kind::associative:
    return read_associative_value(reader, target, context);

  case meta::type_kind::pair:
  case meta::type_kind::tuple: {
    return registered_codec(context, target).read(context, reader);
  }

  case meta::type_kind::variant:
    return read_variant_value(reader, target, context);
  }

  return {errc::unsupported};
}

error write_field(writer& writer, const void* object, const field_runtime_schema& field_schema,
                  const serialization::context& context) {
  const meta::property& field = field_schema.property;
  if (!field.valid()) {
    return {errc::invalid_field};
  }

  const bool uses_indirect_value = field_schema.uses_inline_indirect_value;
  any_ref field_value{};
  if (field_schema.uses_direct_value) {
    field_value = get_field_ref(field_schema, object);
  } else if (!uses_indirect_value) {
    return {errc::unsupported};
  }

  if (!uses_indirect_value && !field_value.valid()) {
    return {errc::unsupported};
  }

  error status = validate_field_for_writer(field_schema.schema, writer.features());
  if (status) {
    return status;
  }

  status = writer.begin_field(field_schema.schema);
  if (status) {
    return status;
  }

  if (uses_indirect_value) {
    status = write_inline_value(writer, get_field_ref(field_schema, object), context);
  } else {
    status = write_serialized_value(writer, field_value, context, &field_schema);
  }

  if (status) {
    return status;
  }

  return writer.end_field();
}

error read_field(reader& reader, void* object, const field_runtime_schema& field_schema,
                 const serialization::context& context) {
  const meta::property& field = field_schema.property;
  if (!field.valid()) {
    return {errc::invalid_field};
  }

  if (!field.writable()) {
    return {errc::invalid_field};
  }

  error status = validate_field_for_reader(field_schema.schema, reader.features());
  if (status) {
    return status;
  }

  const bool uses_indirect_value = field_schema.uses_inline_indirect_value;
  any_ref target{};
  if (field_schema.uses_direct_value) {
    target = get_field_ref(field_schema, object);
  } else if (!uses_indirect_value) {
    return {errc::unsupported};
  }

  if (!uses_indirect_value &&
      (!target.valid() || !target.writable() || target.mutable_data() == nullptr)) {
    return {errc::invalid_field};
  }

  status = reader.begin_field(field_schema.schema);
  if (status) {
    return status;
  }

  if (uses_indirect_value) {
    status = read_inline_value(reader, get_field_ref(field_schema, object), context);
    if (status) {
      return status;
    }

    return reader.end_field();
  }

  status = read_serialized_value(reader, target, context, &field_schema);
  if (status) {
    return status;
  }

  return reader.end_field();
}

error read_configured_field(reader& reader, void* object, const field_runtime_schema& field_schema,
                            const serialization::context& context) {
  const error status = read_field(reader, object, field_schema, context);
  if (status == errc::not_found && !field_schema.schema.required) {
    return apply_field_default(field_schema, object);
  }

  return status;
}

error read_missing_tolerant_field(reader& reader, void* object,
                                  const field_runtime_schema& field_schema,
                                  const serialization::context& context) {
  const error status = read_field(reader, object, field_schema, context);
  if (status != errc::not_found) {
    return status;
  }

  switch (context.config.schema.missing_fields) {
  case serialization::missing_field_policy::reject:
    return status;
  case serialization::missing_field_policy::keep_existing:
    return {};
  case serialization::missing_field_policy::apply_default:
    return apply_field_default(field_schema, object);
  }

  return status;
}

} // namespace caors::serialization::detail

namespace caors::serialization {

codec_ops positional_codec() noexcept {
  return {
      .write_ref = [](const context& ctx, writer& out, const meta::any_ref& host) -> error {
        switch (host.get_type().kind()) {
        case meta::type_kind::pair:
          return detail::write_pair_value(out, meta::make_pair_view(host), ctx);
        case meta::type_kind::tuple:
          return detail::write_tuple_value(out, meta::make_tuple_view(host), ctx);
        default:
          return errc::unsupported;
        }
      },
      .read = [](const context& ctx, reader& in, const meta::any_ref& host) -> error {
        switch (host.get_type().kind()) {
        case meta::type_kind::pair:
          return detail::read_pair_value(in, host, ctx);
        case meta::type_kind::tuple:
          return detail::read_tuple_value(in, host, ctx);
        default:
          return errc::unsupported;
        }
      },
      .make_value_ref = [](const context& ctx, const meta::any_ref& host) -> result<core::value> {
        const auto kind = host.get_type().kind();
        if (kind != meta::type_kind::pair && kind != meta::type_kind::tuple)
          return unexpected{error{errc::unsupported}};
        auto value = kind == meta::type_kind::pair
                         ? detail::make_pair_value(meta::make_pair_view(host), ctx)
                         : detail::make_tuple_value(meta::make_tuple_view(host), ctx);
        if (!value)
          return unexpected{value.error()};
        return detail::import_legacy_value(*value);
      },
  };
}

} // namespace caors::serialization

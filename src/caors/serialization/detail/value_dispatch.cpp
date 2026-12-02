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

// 宿主操作和所选注册表中的 codec 可能来自不同的 layer，调用期间须同时保活。
class registered_codec final {
public:
  registered_codec(const serialization::context& context, const meta::type& host)
      : host_guard_(host), owner_(meta::find(context.effective_type_context(), host.id())),
        codec_guard_(owner_) {}

  [[nodiscard]] const codec_ops* get() const noexcept {
    const auto* record = host_guard_ && codec_guard_
                             ? meta::detail::type_access::registered_data_of(owner_)
                             : nullptr;
    return record ? static_cast<const codec_ops*>(
                        record->find_capability(meta::capability_key_of<codec_ops>()))
                  : nullptr;
  }

private:
  meta::detail::layer_call_guard host_guard_;
  meta::type owner_;
  meta::detail::layer_call_guard codec_guard_;
};

[[nodiscard]] bool codec_can_make_value(const serialization::codec_ops* ops) noexcept {
  return ops != nullptr && (ops->make_value != nullptr || ops->make_value_ref != nullptr);
}

[[nodiscard]] bool codec_can_write(const serialization::codec_ops* ops) noexcept {
  return ops != nullptr && (ops->write != nullptr || ops->write_ref != nullptr);
}

[[nodiscard]] bool codec_can_read(const serialization::codec_ops* ops) noexcept {
  return ops != nullptr && ops->read != nullptr;
}

[[nodiscard]] bool metadata_to_value(const meta::metadata_value& source, meta::value& target) {
  if (source.is_null()) {
    target = meta::value::null();
    return true;
  }
  if (const bool* value = source.try_as_bool()) {
    target = meta::value{*value};
    return true;
  }
  if (const std::int64_t* value = source.try_as_i64()) {
    target = meta::value{*value};
    return true;
  }
  if (const std::uint64_t* value = source.try_as_u64()) {
    target = meta::value{*value};
    return true;
  }
  if (const double* value = source.try_as_f64()) {
    target = meta::value{*value};
    return true;
  }
  if (const core::string* value = source.try_as_string()) {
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

[[nodiscard]] variant_result make_value_with_codec_ops(const serialization::codec_ops* ops,
                                                       const serialization::context& context,
                                                       const any_ref& value) {
  if (!codec_can_make_value(ops)) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  if (ops->make_value_ref != nullptr) {
    return ops->make_value_ref(context, value);
  }

  any copied = value.to_any();
  if (!copied.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  return ops->make_value(context, copied);
}

[[nodiscard]] error write_with_codec_ops(const serialization::codec_ops* ops,
                                         const serialization::context& context, writer& writer,
                                         const any_ref& value) {
  if (!codec_can_write(ops)) {
    return {errc::unsupported};
  }

  if (ops->write_ref != nullptr) {
    return ops->write_ref(context, writer, value);
  }

  any copied = value.to_any();
  if (!copied.valid()) {
    return {errc::unsupported};
  }

  return ops->write(context, writer, copied);
}

[[nodiscard]] error read_with_codec_ops(const serialization::codec_ops* ops,
                                        const serialization::context& context, reader& reader,
                                        const any_ref& target) {
  return codec_can_read(ops) && context.satisfies(ops->requirement)
             ? ops->read(context, reader, target)
             : error{errc::unsupported};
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
  if (codec_can_make_value(codec)) {
    return make_value_with_codec_ops(codec, context, value);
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
  if (codec_can_write(codec)) {
    return write_with_codec_ops(codec, context, writer, value);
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
  if (codec_can_read(codec)) {
    return read_with_codec_ops(codec, context, reader, target);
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
    const registered_codec codec{context, value.get_type()};
    return make_value_with_codec_ops(codec.get(), context, value);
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
    const registered_codec codec{context, value.get_type()};
    return write_with_codec_ops(codec.get(), context, writer, value);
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
    const registered_codec codec{context, target.get_type()};
    return read_with_codec_ops(codec.get(), context, reader, target);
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
      .make_value_ref = [](const context& ctx, const meta::any_ref& host) -> variant_result {
        switch (host.get_type().kind()) {
        case meta::type_kind::pair:
          return detail::make_pair_value(meta::make_pair_view(host), ctx);
        case meta::type_kind::tuple:
          return detail::make_tuple_value(meta::make_tuple_view(host), ctx);
        default:
          return unexpected{error{errc::unsupported}};
        }
      },
  };
}

} // namespace caors::serialization

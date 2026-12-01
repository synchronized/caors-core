// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/operations.h"

#include "detail/polymorphic.h"

#include "caors/meta/object.h"
#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/serialization/detail/scratch_memory.h"

#include <typeinfo>
#include <utility>

namespace caors::serialization {

namespace detail {
namespace {

// 字段访问器接收动态类型的地址；多继承时 object 子对象可以位于非零偏移处。
void* polymorphic_target_address(const serialization::context& context, meta::object& object,
                                 const meta::type& expected) {
  const auto actual = context.effective_type_context().get_registry().find_type(typeid(object));
  if (!actual || actual.id() != expected.id() || object.type_id() != expected.id()) {
    return nullptr;
  }
  return dynamic_cast<void*>(&object);
}

} // namespace

bool object_requires_polymorphic_envelope(type_id declared_id,
                                          const meta::object& object) noexcept {
  const meta::type_id dynamic_id = object.type_id();
  return declared_id && dynamic_id && dynamic_id != declared_id;
}

variant_result to_polymorphic_object_serialization_value(const serialization::context& context,
                                                         type_id declared_id,
                                                         const meta::object& object) {
  const meta::type_id dynamic_id = object.type_id();
  if (!declared_id || !dynamic_id) {
    return caors::unexpected{caors::error{error_domain::serialization, errc::invalid_type}};
  }

  const auto& registry = context.effective_type_context().get_registry();
  const meta::type dynamic_type = registry.find_type(typeid(object));
  if (!dynamic_type) {
    return caors::unexpected{caors::error{error_domain::serialization, errc::missing_type}};
  }
  if (dynamic_type.id() != dynamic_id || !registry.is_a(dynamic_id, declared_id)) {
    return caors::unexpected{caors::error{error_domain::serialization, errc::invalid_type}};
  }

  variant_result value =
      to_serialization_value(context, dynamic_type, dynamic_cast<const void*>(&object));
  if (value.failed() || dynamic_id == declared_id) {
    return value;
  }

  return make_polymorphic_envelope(dynamic_type.guid(), dynamic_type.name(), *std::move(value),
                                   context);
}

error serialize_polymorphic_object(const serialization::context& context, type_id declared_id,
                                   const meta::object& object, writer& writer) {
  variant_result value = to_polymorphic_object_serialization_value(context, declared_id, object);
  if (value.failed()) {
    return value.error();
  }

  return serialization::write_value_to(writer, *value);
}

bool is_polymorphic_value(const serialization::context& context, const variant& value) noexcept {
  return is_polymorphic_envelope(value, context);
}

error deserialize_polymorphic_object_into(const serialization::context& context,
                                          type_id declared_id, meta::object& object,
                                          const variant& value) {
  result<meta::type> dynamic_type = resolve_polymorphic_meta_type(declared_id, value, context);
  if (dynamic_type.failed()) {
    return dynamic_type.error();
  }

  void* target = polymorphic_target_address(context, object, *dynamic_type);
  if (target == nullptr) {
    return {error_domain::serialization, errc::invalid_type};
  }

  const variant* stored_value = read_polymorphic_value(value, context);
  if (stored_value == nullptr) {
    return {error_domain::serialization, errc::not_found};
  }

  detail::scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
  variant_reader reader{*stored_value, scratch_scope.resource()};
  return deserialize(context, *dynamic_type, target, reader);
}

error deserialize_polymorphic_object_into(const serialization::context& context,
                                          type_id declared_id, meta::object& object,
                                          reader& reader) {
  type_guid dynamic_guid{};
  error status = reader.read_polymorphic_type_guid(context, dynamic_guid);
  if (status) {
    return status;
  }

  result<meta::type> dynamic_type =
      resolve_polymorphic_meta_type(context, declared_id, dynamic_guid);
  if (dynamic_type.failed()) {
    return dynamic_type.error();
  }

  void* target = polymorphic_target_address(context, object, *dynamic_type);
  if (target == nullptr) {
    return {error_domain::serialization, errc::invalid_type};
  }

  status = reader.begin_polymorphic_value(context);
  if (status) {
    return status;
  }

  status = deserialize(context, *dynamic_type, target, reader);
  if (status) {
    (void)reader.end_polymorphic_value();
    return status;
  }

  return reader.end_polymorphic_value();
}

} // namespace detail

} // namespace caors::serialization

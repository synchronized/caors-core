// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "construction.h"
#include "helpers.h"
#include "polymorphic.h"

#include "caors/meta/cap/optional.h"
#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/meta/value.h"
#include "caors/serialization/detail/scratch_memory.h"

#include <limits>
#include <new>
#include <optional>
#include <string>

namespace caors::serialization::detail {
namespace {

struct polymorphic_destroy_context {
  memory::memory_resource* allocation_resource = nullptr;
  memory::memory_resource* value_resource = nullptr;
  meta::resource_destroy_fn destroy = nullptr;
};

void destroy_polymorphic_constructed_value(void* user_data, void* value) noexcept {
  auto* context = static_cast<polymorphic_destroy_context*>(user_data);
  if (context == nullptr) {
    return;
  }

  if (context->destroy != nullptr && value != nullptr) {
    context->destroy(context->value_resource, value);
  }

  memory::destroy(context, context->allocation_resource);
}

[[nodiscard]] owned_constructed_value
construct_polymorphic_value(const meta::type& dynamic_type, const meta::indirect_view& indirect,
                            const serialization::context& context) {
  serialization::context construction_context = context;
  const bool can_transfer_destroy_context =
      context.effective_result_resource() != nullptr && indirect.can_set_value_with_context();
  if (!can_transfer_destroy_context) {
    construction_context.resolvers.memory.result_resource = nullptr;
  }

  return construct_owned_value(dynamic_type, construction_context,
                               construction_site::polymorphic_value, construction_request_no_index,
                               true, can_transfer_destroy_context);
}

} // namespace

[[nodiscard]] error read_size_value(reader& reader, std::size_t& value) {
  std::uint64_t unsigned_value = 0;
  if (reader.read_u64(unsigned_value).succeeded()) {
    if (unsigned_value > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
      return {errc::invalid_argument};
    }

    value = static_cast<std::size_t>(unsigned_value);
    return {};
  }

  std::int64_t signed_value = 0;
  if (reader.read_i64(signed_value).failed() || signed_value < 0 ||
      static_cast<std::uint64_t>(signed_value) >
          static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
    return {errc::invalid_argument};
  }

  value = static_cast<std::size_t>(signed_value);
  return {};
}

[[nodiscard]] const meta::enum_ops* enum_ops(const any_ref& value) noexcept {
  return value.get_type().get_raw_ops<meta::enum_ops>();
}

[[nodiscard]] bool type_uses_inline_indirect_value(const any_ref& value) noexcept {
  const meta::type type = value.get_type();
  return type &&
         (type.kind() == meta::type_kind::raw_pointer || type.kind() == meta::type_kind::wrapper) &&
         type.wrapper() == meta::wrapper_semantics::inline_value;
}

[[nodiscard]] bool type_is_enumeration(const any_ref& value) noexcept {
  return value.get_type().kind() == meta::type_kind::enumeration;
}

[[nodiscard]] variant_result make_enum_value(const any_ref& value) {
  const meta::enum_ops* data = enum_ops(value);
  if (value.get_type().kind() != meta::type_kind::enumeration || data == nullptr ||
      value.data() == nullptr) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  if (data->is_signed) {
    if (data->to_i64 == nullptr) {
      return caors::unexpected{caors::error{errc::unsupported}};
    }

    return variant::from(data->to_i64(value.data()));
  }

  if (data->to_u64 == nullptr) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  return variant::from(data->to_u64(value.data()));
}

[[nodiscard]] error write_enum_value(writer& writer, const any_ref& value) {
  const meta::enum_ops* data = enum_ops(value);
  if (value.get_type().kind() != meta::type_kind::enumeration || data == nullptr ||
      value.data() == nullptr) {
    return {errc::unsupported};
  }

  if (data->is_signed) {
    if (data->to_i64 == nullptr) {
      return {errc::unsupported};
    }

    return writer.write_i64(data->to_i64(value.data()));
  }

  if (data->to_u64 == nullptr) {
    return {errc::unsupported};
  }

  return writer.write_u64(data->to_u64(value.data()));
}

[[nodiscard]] error read_enum_value(reader& reader, const any_ref& target) {
  const meta::enum_ops* data = enum_ops(target);
  if (target.get_type().kind() != meta::type_kind::enumeration || data == nullptr ||
      target.mutable_data() == nullptr || data->from_i64 == nullptr || data->from_u64 == nullptr) {
    return {errc::unsupported};
  }

  if (data->is_signed) {
    std::int64_t signed_value = 0;
    if (reader.read_i64(signed_value).succeeded()) {
      return data->from_i64(target.mutable_data(), signed_value) ? error{}
                                                                 : error{errc::invalid_argument};
    }

    std::uint64_t unsigned_value = 0;
    if (reader.read_u64(unsigned_value).succeeded()) {
      return data->from_u64(target.mutable_data(), unsigned_value) ? error{}
                                                                   : error{errc::invalid_argument};
    }

    return {errc::unsupported};
  }

  std::uint64_t unsigned_value = 0;
  if (reader.read_u64(unsigned_value).succeeded()) {
    return data->from_u64(target.mutable_data(), unsigned_value) ? error{}
                                                                 : error{errc::invalid_argument};
  }

  std::int64_t signed_value = 0;
  if (reader.read_i64(signed_value).succeeded()) {
    return data->from_i64(target.mutable_data(), signed_value) ? error{}
                                                               : error{errc::invalid_argument};
  }

  return {errc::unsupported};
}

[[nodiscard]] variant_result
make_polymorphic_indirect_value(const meta::indirect_view& indirect,
                                const serialization::context& context) {
  if (!indirect.valid() || !indirect.has_value() || !indirect.can_set_value()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  const type_id declared_type = indirect.get_value_type().id();
  const type_id dynamic_type_id = indirect.get_dynamic_value_type().id();
  if (!declared_type) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }
  if (!dynamic_type_id) {
    return caors::unexpected{caors::error{errc::missing_type}};
  }
  if (dynamic_type_id == declared_type) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  if (!meta::is_a(context.effective_type_context(), dynamic_type_id, declared_type)) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  const meta::type dynamic_type = meta::find(context.effective_type_context(), dynamic_type_id);
  if (!dynamic_type || !dynamic_type.guid()) {
    return caors::unexpected{caors::error{errc::invalid_type}};
  }

  const any_ref dynamic_value = indirect.dynamic_value_ref();
  if (!dynamic_value.valid() || dynamic_value.get_type().id() != dynamic_type_id) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  variant_result value = make_serialized_value(dynamic_value, context);
  if (value.failed()) {
    return value;
  }

  return make_polymorphic_envelope(dynamic_type, *std::move(value), context);
}

[[nodiscard]] error read_polymorphic_indirect_value(reader& reader,
                                                    const meta::indirect_view& indirect,
                                                    const serialization::context& context) {
  if (!indirect.valid() || !indirect.writable() ||
      (!indirect.can_set_value() && !indirect.can_set_value_with_context())) {
    return {errc::unsupported};
  }

  type_guid dynamic_guid{};
  error status = reader.read_polymorphic_type_guid(context, dynamic_guid);
  if (status) {
    return status;
  }

  result<meta::type> dynamic_type =
      resolve_polymorphic_meta_type(context, indirect.get_value_type().id(), dynamic_guid);
  if (dynamic_type.failed()) {
    return dynamic_type.error();
  }

  if (!*dynamic_type) {
    return {errc::unsupported};
  }

  owned_constructed_value instance =
      construct_polymorphic_value(*dynamic_type, indirect, context);
  if (!instance.valid()) {
    return {errc::unsupported};
  }

  const meta::type reflected_dynamic_type =
      meta::find(context.effective_type_context(), dynamic_type->id());
  if (!reflected_dynamic_type) {
    return {errc::not_found};
  }

  status = reader.begin_polymorphic_value(context);
  if (status == errc::unsupported) {
    const variant* current = reader.current_variant();
    if (current == nullptr || !is_polymorphic_envelope(*current, context)) {
      return status;
    }

    const variant* stored_value = read_polymorphic_value(*current, context);
    if (stored_value == nullptr) {
      return {errc::not_found};
    }

    scratch_memory_scope scratch_scope{context.effective_scratch_resource()};
    variant_reader value_reader{*stored_value, scratch_scope.resource()};
    status = deserialize(context, reflected_dynamic_type, instance.data(), value_reader);
    if (status) {
      return status;
    }
  } else {
    if (status) {
      return status;
    }

    status = deserialize(context, reflected_dynamic_type, instance.data(), reader);
    const error end_status = reader.end_polymorphic_value();
    if (status) {
      return status;
    }
    if (end_status) {
      return end_status;
    }
  }

  if (instance.uses_resource_destroy()) {
    memory::memory_resource* resource = context.effective_result_resource();
    if (resource == nullptr) {
      return {errc::invalid_argument};
    }

    void* context_storage = ::caors::memory::detail::try_resource_allocate(
        *resource, sizeof(polymorphic_destroy_context), alignof(polymorphic_destroy_context));
    if (context_storage == nullptr) {
      return {errc::unsupported};
    }

    auto* destroy_context = ::new (context_storage) polymorphic_destroy_context{
        resource,
        instance.resource(),
        instance.resource_destroy(),
    };
    const caors::meta::cap::wrapper_set_context set_context{
        destroy_context,
        &destroy_polymorphic_constructed_value,
        resource,
    };
    if (!indirect.set_value(dynamic_type->id(), instance.data(), set_context)) {
      memory::destroy(destroy_context, destroy_context->allocation_resource);
      return {errc::invalid_field};
    }

    instance.release();
    return {};
  }

  if (!indirect.set_value(dynamic_type->id(), instance.data())) {
    return {errc::invalid_field};
  }

  instance.release();
  return {};
}

[[nodiscard]] error read_constructed_indirect_value(reader& reader,
                                                    const meta::indirect_view& indirect,
                                                    const serialization::context& context) {
  const meta::type value_type = indirect.get_value_type();
  if (!value_type || (!indirect.can_emplace_value() && !indirect.can_set_value() &&
                      !indirect.can_set_value_with_context())) {
    return {errc::invalid_type};
  }

  serialization::context construction_context = context;
  const bool can_emplace_constructed_value = indirect.can_emplace_value();
  const bool can_transfer_destroy_context =
      context.effective_result_resource() != nullptr && indirect.can_set_value_with_context();
  if (!can_transfer_destroy_context && !can_emplace_constructed_value) {
    construction_context.resolvers.memory.result_resource = nullptr;
  }

  owned_constructed_value instance =
      construct_owned_value(value_type, construction_context, construction_site::indirect_value,
                            construction_request_no_index, true, can_transfer_destroy_context);
  if (!instance.valid()) {
    return {errc::invalid_type};
  }

  any_ref value = meta::detail::any_ref_access::from_erased(value_type, instance.data(), true);
  if (!value.valid() || !value.writable()) {
    return {errc::invalid_field};
  }

  error status = read_serialized_value(reader, value, context);
  if (status) {
    return status;
  }

  if (instance.uses_resource_destroy()) {
    memory::memory_resource* resource = context.effective_result_resource();
    if (resource == nullptr) {
      return {errc::invalid_argument};
    }

    void* context_storage = ::caors::memory::detail::try_resource_allocate(
        *resource, sizeof(polymorphic_destroy_context), alignof(polymorphic_destroy_context));
    if (context_storage == nullptr) {
      return {errc::unsupported};
    }

    auto* destroy_context = ::new (context_storage) polymorphic_destroy_context{
        resource,
        instance.resource(),
        instance.resource_destroy(),
    };
    const caors::meta::cap::wrapper_set_context set_context{
        destroy_context,
        &destroy_polymorphic_constructed_value,
        resource,
    };
    if (!indirect.set_value(value_type.id(), instance.data(), set_context)) {
      memory::destroy(destroy_context, destroy_context->allocation_resource);
      return {errc::invalid_field};
    }

    instance.release();
    return {};
  }

  if (indirect.can_emplace_value()) {
    if (!indirect.emplace_value(value_type.id(), instance.data())) {
      return {errc::invalid_field};
    }

    return {};
  }

  if (!indirect.set_value(value_type.id(), instance.data())) {
    return {errc::invalid_field};
  }

  instance.release();
  return {};
}

[[nodiscard]] variant_result make_inline_value(const any_ref& host,
                                               const serialization::context& context) {
  const meta::detail::layer_call_guard guard{host.get_type()};
  if (!guard)
    return caors::unexpected{caors::error{errc::unsupported}};
  if (meta::detail::selected_binding<meta::cap::optional>(host.get_type())) {
    auto view = host.capability<meta::cap::optional>();
    if (!view)
      return caors::unexpected{caors::error{errc::unsupported}};
    if (!view->has_value())
      return variant::null();
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return caors::unexpected{status};
    return make_serialized_value(view->value().try_borrow_const(), nested);
  }

  const auto indirect = host.get_capability<meta::indirect_capability>();
  if (!indirect.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  if (!indirect.has_value()) {
    return variant::null();
  }

  serialization::context nested_context{};
  if (const error status = context.enter_nested_value(nested_context); status) {
    return caors::unexpected{status};
  }

  variant_result polymorphic = make_polymorphic_indirect_value(indirect, nested_context);
  if (polymorphic.succeeded()) {
    return polymorphic;
  }
  if (polymorphic.error() != errc::unsupported) {
    return polymorphic;
  }

  const any_ref value = indirect.value_ref();
  if (!value.valid()) {
    return caors::unexpected{caors::error{errc::unsupported}};
  }

  return make_serialized_value(value, nested_context);
}

[[nodiscard]] error write_inline_value(writer& writer, const any_ref& host,
                                       const serialization::context& context) {
  const meta::detail::layer_call_guard guard{host.get_type()};
  if (!guard)
    return errc::unsupported;
  if (meta::detail::selected_binding<meta::cap::optional>(host.get_type())) {
    auto view = host.capability<meta::cap::optional>();
    if (!view)
      return errc::unsupported;
    if (!view->has_value())
      return writer.write_null();
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return status;
    return write_serialized_value(writer, view->value().try_borrow_const(), nested);
  }

  const auto indirect = host.get_capability<meta::indirect_capability>();
  if (!indirect.valid()) {
    return {errc::unsupported};
  }

  if (!indirect.has_value()) {
    return writer.write_null();
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  variant_result polymorphic = make_polymorphic_indirect_value(indirect, nested_context);
  if (polymorphic.succeeded()) {
    return serialization::write_value_to(writer, *polymorphic);
  }
  if (polymorphic.error() != errc::unsupported) {
    return polymorphic.error();
  }

  const any_ref value = indirect.value_ref();
  if (!value.valid()) {
    return {errc::unsupported};
  }

  return write_serialized_value(writer, value, nested_context);
}

[[nodiscard]] error read_inline_value(reader& reader, const any_ref& host,
                                      const serialization::context& context) {
  const meta::detail::layer_call_guard guard{host.get_type()};
  if (!guard)
    return errc::unsupported;
  if (const auto* binding = meta::detail::selected_binding<meta::cap::optional>(host.get_type())) {
    const auto facade = host.get_type().capability<meta::cap::optional>();
    auto view = facade.bind<meta::cap::access::read_write>(host);
    if (!view)
      return errc::invalid_field;
    if (reader.is_null())
      return view->reset() ? error{} : error{errc::invalid_field};
    serialization::context nested{};
    if (auto status = context.enter_nested_value(nested))
      return status;
    if (view->has_value()) {
      auto value = view->value().try_borrow();
      return value ? read_serialized_value(reader, value, nested) : error{errc::invalid_field};
    }
    if (!binding->ops.emplace)
      return errc::invalid_field;
    const auto element = facade.value_type();
    auto candidate = construct_value(element, nested, construction_site::indirect_value);
    if (!element.same_context_type(candidate.get_type()))
      return errc::invalid_type;
    if (auto status = read_serialized_value(reader, candidate.ref(), nested))
      return status;
    return view->emplace(std::move(candidate)) ? error{} : error{errc::invalid_field};
  }

  const auto indirect = host.get_capability<meta::indirect_capability>();
  if (!indirect.valid() || !indirect.writable()) {
    return {errc::invalid_field};
  }

  if (reader.is_null()) {
    if (!indirect.reset()) {
      return {errc::invalid_field};
    }

    return {};
  }

  serialization::context nested_context{};
  if (const error nested_status = context.enter_nested_value(nested_context); nested_status) {
    return nested_status;
  }

  if (reader.is_polymorphic_envelope(context)) {
    return read_polymorphic_indirect_value(reader, indirect, nested_context);
  }

  if (!indirect.has_value() && !indirect.ensure_value(context.effective_result_resource())) {
    if (indirect.can_emplace_value() || indirect.can_set_value() ||
        indirect.can_set_value_with_context()) {
      return read_constructed_indirect_value(reader, indirect, nested_context);
    }

    return {errc::invalid_field};
  }

  any_ref value = indirect.value_ref();
  if (!value.valid() || !value.writable() || value.mutable_data() == nullptr) {
    return {errc::invalid_field};
  }

  return read_serialized_value(reader, value, nested_context);
}

} // namespace caors::serialization::detail

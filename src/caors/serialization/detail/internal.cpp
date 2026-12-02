// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/error.h"
#include "construction.h"
#include "helpers.h"
#include "polymorphic.h"

#include "caors/meta/cap/enumeration.h"
#include "caors/meta/cap/optional.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/detail/wrapper_storage.h"
#include "caors/meta/query.h"
#include "caors/meta/type.h"
#include "caors/meta/value.h"
#include "caors/serialization/detail/scratch_memory.h"

#include <limits>
#include <new>
#include <optional>
#include <string>
#include <utility>

namespace caors::serialization::detail {
namespace {

// 旧内联格式的指针操作只在一次读写及其注册层调用保护期内借用。
class inline_wrapper {
public:
  inline_wrapper(const any_ref& host, const serialization::context& context)
      : host_(host), types_(context.effective_type_context().get_registry()),
        element_(host.get_type().get_value_type()) {
    const auto* record = meta::detail::type_access::data_of(host.get_type());
    if (record && type_uses_inline_indirect_value(host)) {
      const auto* stored = std::get_if<const meta::detail::wrapper_storage*>(&record->builtin());
      if (stored)
        ops_ = *stored;
    }
  }

  bool valid() const noexcept { return host_ && element_ && ops_ && ops_->valid(); }
  bool writable() const noexcept { return valid() && host_.writable(); }
  meta::type get_value_type() const noexcept { return element_; }
  bool has_value() const { return valid() && ops_->has_value && ops_->has_value(host_.data()); }

  meta::type get_dynamic_value_type() const {
    if (!valid() || !ops_->dynamic_type)
      return element_;
    const auto* actual = ops_->dynamic_type(host_.data());
    return actual ? types_.find_type(*actual) : element_;
  }

  any_ref value_ref() const {
    if (!valid())
      return {};
    return borrow(element_, ops_->value, ops_->mutable_value);
  }
  any_ref dynamic_value_ref() const {
    if (!valid())
      return {};
    if (!ops_->dynamic_value && !(writable() && ops_->mutable_dynamic_value))
      return value_ref();
    return borrow(get_dynamic_value_type(), ops_->dynamic_value, ops_->mutable_dynamic_value);
  }

  bool can_emplace_value() const noexcept { return valid() && ops_->emplace_value; }
  bool can_set_value() const noexcept { return valid() && ops_->set_value; }
  bool can_set_value_with_context() const noexcept {
    return valid() && ops_->set_value_with_context;
  }
  bool reset() const { return writable() && ops_->reset && ops_->reset(host_.mutable_data()); }
  bool ensure_value(memory_resource* resource) const {
    return writable() && ops_->ensure_value && ops_->ensure_value(host_.mutable_data(), resource);
  }
  bool emplace_value(type_id id, void* value) const {
    void* base = adjust(id, value);
    return base && ops_->emplace_value && ops_->emplace_value(host_.mutable_data(), base);
  }
  bool set_value(type_id id, void* value) const {
    void* base = adjust(id, value);
    return base && ops_->set_value && ops_->set_value(host_.mutable_data(), base);
  }
  bool set_value(type_id id, void* value, const meta::cap::wrapper_set_context& context) const {
    void* base = adjust(id, value);
    return base && context.valid() && ops_->set_value_with_context &&
           ops_->set_value_with_context(host_.mutable_data(), base, context);
  }

private:
  using storage = meta::detail::wrapper_storage;
  any_ref borrow(meta::type type, storage::const_value_fn read,
                 storage::mutable_value_fn write) const {
    if (!type)
      return {};
    if (writable() && write) {
      if (void* value = write(host_.mutable_data()))
        return meta::detail::any_ref_access::from_erased(type, value, true);
    }
    const void* value = read ? read(host_.data()) : nullptr;
    return value ? meta::detail::any_ref_access::from_erased(type, value, false) : any_ref{};
  }
  void* adjust(type_id id, void* value) const {
    return writable() && id && value ? types_.upcast(id, element_.id(), value) : nullptr;
  }
  const any_ref& host_;
  const meta::registry& types_;
  meta::type element_;
  const storage* ops_{};
};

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
construct_polymorphic_value(const meta::type& dynamic_type, const inline_wrapper& indirect,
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

std::optional<meta::cap::enumeration_number> enum_number(const any_ref& value) {
  auto view = value.capability<meta::cap::enumeration>();
  return view ? view->read() : std::nullopt;
}

// DOM 区分整数符号，优先读取绑定的规范类型。跨符号输入在转换前检查范围。
template <typename Native, typename Other>
error read_enum_integer(reader& input,
                        const meta::cap::enumeration_view<meta::cap::access::read_write>& view,
                        error (reader::*read_native)(Native&),
                        error (reader::*read_other)(Other&)) {
  Native value{};
  if ((input.*read_native)(value).failed()) {
    Other other{};
    if ((input.*read_other)(other).failed())
      return errc::unsupported;
    if (!std::in_range<Native>(other))
      return errc::invalid_argument;
    value = static_cast<Native>(other);
  }
  return view.write(value) ? error{} : error{errc::invalid_argument};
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

[[nodiscard]] bool type_uses_inline_indirect_value(const any_ref& value) noexcept {
  const meta::type type = value.get_type();
  return type &&
         (type.kind() == meta::type_kind::raw_pointer || type.kind() == meta::type_kind::wrapper) &&
         type.wrapper() == meta::wrapper_semantics::inline_value;
}

[[nodiscard]] variant_result make_enum_value(const any_ref& value) {
  auto number = enum_number(value);
  if (!number)
    return caors::unexpected{caors::error{errc::unsupported}};
  return std::visit([](auto n) { return variant::from(n); }, *number);
}

[[nodiscard]] error write_enum_value(writer& output, const any_ref& value) {
  auto number = enum_number(value);
  if (!number)
    return errc::unsupported;
  if (const auto* signed_value = std::get_if<std::int64_t>(&*number))
    return output.write_i64(*signed_value);
  return output.write_u64(std::get<std::uint64_t>(*number));
}

[[nodiscard]] error read_enum_value(reader& input, const any_ref& target) {
  using namespace meta::cap;
  const auto type = target.get_type();
  const meta::detail::layer_call_guard guard{type};
  if (!guard)
    return errc::unsupported;
  const auto* binding = meta::detail::selected_binding<enumeration>(type);
  if (!binding || !binding->ops.write)
    return errc::unsupported;
  auto view = target.capability<enumeration, access::read_write>();
  if (!view)
    return errc::unsupported;
  return binding->data.is_signed
             ? read_enum_integer(input, *view, &reader::read_i64, &reader::read_u64)
             : read_enum_integer(input, *view, &reader::read_u64, &reader::read_i64);
}

[[nodiscard]] variant_result
make_polymorphic_indirect_value(const inline_wrapper& indirect,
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

[[nodiscard]] error read_polymorphic_indirect_value(reader& reader, const inline_wrapper& indirect,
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

[[nodiscard]] error read_constructed_indirect_value(reader& reader, const inline_wrapper& indirect,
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
    return make_serialized_value(
        meta::detail::any_ref_access::read_only(view->value().try_borrow_const()), nested);
  }

  const inline_wrapper indirect{host, context};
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
    return write_serialized_value(
        writer, meta::detail::any_ref_access::read_only(view->value().try_borrow_const()), nested);
  }

  const inline_wrapper indirect{host, context};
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

  const inline_wrapper indirect{host, context};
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

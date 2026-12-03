// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property_binding.h"
#include "caors/meta/detail/property_access.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta {

result<property_binding> property_binding::bind(const registry_ref& registry, const type& owner,
                                                string_name name) {
  if (!registry.owns(owner))
    return unexpected{error{registration_errc::invalid_type}};
  const auto member = owner.find_property(name, member_search::local_only);
  if (!member)
    return unexpected{error{registration_errc::invalid_field}};
  return bind(registry, member);
}

result<property_binding> property_binding::bind(const registry_ref& registry,
                                                const property& member) {
  return bind(registry, member.get_owner_type(), member);
}

result<property_binding> property_binding::bind(const registry_ref& registry, const type& host,
                                                const property& member) {
  const auto owner = member.get_owner_type();
  if (!registry.owns(host) || !registry.owns(owner))
    return unexpected{error{registration_errc::invalid_type}};
  property_binding reader;
  for (auto current = host; !current.same_context_type(owner); current = current.parent()) {
    const auto* record = detail::type_access::registered_data_of(current);
    const auto* cast = record ? record->parent_cast() : nullptr;
    if (!cast || !cast->valid())
      return unexpected{error{registration_errc::invalid_type}};
    reader.base_path_.push_back(*cast);
  }
  reader.property_ = member;
  const auto* data = detail::property_access::data_of(reader.property_);
  if (!data)
    return unexpected{error{registration_errc::invalid_field}};
  const auto storage = data->storage_info(detail::type_access::registry_of(owner));
  if ((storage.kind != detail::property_storage_kind::member &&
       storage.kind != detail::property_storage_kind::accessor) ||
      !registry.owns(storage.value_type))
    return unexpected{error{registration_errc::invalid_field}};
  reader.owner_ = host;
  reader.value_type_ = storage.value_type;
  reader.has_getter_ = storage.has_getter;
  reader.const_borrow_ = storage.const_borrow;
  reader.mutable_borrow_ = storage.mutable_borrow;
  reader.copy_setter_ = storage.copy_setter;
  reader.move_setter_ = storage.move_setter;
  return reader;
}

const void* property_binding::declaring_address(const void* host) const noexcept {
  for (const auto& cast : base_path_)
    host = cast.const_upcast(host);
  return host;
}

void* property_binding::declaring_address(void* host) const noexcept {
  for (const auto& cast : base_path_)
    host = cast.mutable_upcast(host);
  return host;
}

bool property_binding::accepts(const_any_ref object) const noexcept {
  return object && owner_.same_context_type(object.get_type());
}

const_any_ref property_binding::borrow(const_any_ref object) const {
  if (!const_borrow_ || !accepts(object))
    return {};
  const auto* data = detail::property_access::data_of(property_);
  return detail::any_ref_access::from_erased(value_type_,
                                             data->data(declaring_address(object.data())), false);
}

any_ref property_binding::borrow_mutable(const any_ref& object) const {
  if (!mutable_borrow_ || !accepts(object) || !object.mutable_data())
    return {};
  const auto* data = detail::property_access::data_of(property_);
  return detail::any_ref_access::from_erased(
      value_type_, data->mutable_data(declaring_address(object.mutable_data())), true);
}

bool property_binding::set(const any_ref& object, const any& value) const {
  return set_copy(object, value.ref());
}

bool property_binding::set_copy(const any_ref& object, const_any_ref source) const {
  if (!copy_setter_ || !object.mutable_data() || !accepts(object) ||
      !value_type_.same_context_type(source.get_type()))
    return false;
  return detail::property_access::data_of(property_)->try_set_value(
      {.object = declaring_address(object.mutable_data()), .exact_copy = source.data()});
}

bool property_binding::set_move(const any_ref& object, any& source) const {
  if (!move_setter_ || !object.mutable_data() || !accepts(object) ||
      !value_type_.same_context_type(source.get_type()))
    return false;
  return detail::property_access::data_of(property_)->try_set_value(
      {.object = declaring_address(object.mutable_data()), .exact_move = source.mutable_data()});
}

any property_binding::read(const_any_ref object, memory_resource* resource) const {
  if (!has_getter_ || !accepts(object))
    return {};
  if (const_borrow_) {
    const auto ref = borrow(object);
    return ref ? any::copy_from_raw(value_type_, ref.data(), resource) : any{};
  }
  return detail::property_access::data_of(property_)->get_value(declaring_address(object.data()),
                                                                value_type_, resource);
}

} // namespace caors::meta

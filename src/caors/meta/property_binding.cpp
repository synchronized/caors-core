// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/property_access.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/property/binding.h"

#include "detail/registry_state.h"

namespace caors::meta {
namespace {
template <typename Ref> struct property_location {
  const detail::property_record* record;
  type native;
  Ref object;
  const void* host;
  property_permissions permissions;

  location_access access() const {
    const bool mut = object.writable();
    return {true,
            permissions.readable,
            permissions.const_borrow,
            mut && permissions.mutable_borrow,
            mut && permissions.copy_write,
            mut && permissions.move_write};
  }

  bool aliases_owner(const any& owner) const {
    const auto address = reinterpret_cast<std::uintptr_t>(host);
    const auto start = reinterpret_cast<std::uintptr_t>(owner.data());
    return address >= start && address - start < owner.size();
  }

  const_any_ref borrow_const() const {
    return detail::any_ref_access::from_erased(native, record->data(object.data()));
  }
  any_ref borrow_mutable() const {
    return detail::any_ref_access::from_erased(native, record->mutable_data(object.data()));
  }
  result<any> read(memory_resource* r) const { return record->read(object.data(), native, r); }
  result<void> write_copy(const const_any_ref& source) const {
    return record->set_copy(object.data(), source.data(), native);
  }
  result<void> write_move(any& source) const {
    return record->set_move(object.data(), source.data(), native);
  }
};
} // namespace

result<property_binding> property_binding::compile(const type& host, const property& member) {
  const auto* registry = detail::type_access::registry_of(host);
  const auto owner = member.get_owner_type();
  const auto* record = detail::property_access::data_of(member);
  if (!host || !owner || !registry || detail::type_access::registry_of(owner) != registry)
    return unexpected{error{registration_errc::invalid_type}};
  if (!record)
    return unexpected{error{registration_errc::invalid_field}};

  property_binding binding;
  if (!host.same_context_type(owner) && registry->frozen()) {
    const auto* state = detail::registry_access::state(*registry);
    const auto* field = state->find_property(host.id(), member.name());
    if (!field || !field->castable || field->member != record)
      return unexpected{error{registration_errc::invalid_type}};
    binding.base_path_ = state->cast_path(*field);
  }

  const auto info = record->storage_info(registry);
  if (info.kind == detail::property_storage_kind::global || !info.value_type ||
      detail::type_access::registry_of(info.value_type) != registry)
    return unexpected{error{registration_errc::invalid_field}};
  binding.owner_ = host;
  binding.declaring_ = owner;
  binding.record_ = record;
  binding.value_type_ = info.value_type;
  const auto* storage = info.value_type.storage_ops();
  const auto* ops = info.value_type.native_ops();
  binding.permissions_ = {
      info.has_getter && (!info.const_borrow || (storage && storage->copy_construct)),
      info.const_borrow,
      info.mutable_borrow,
      info.has_setter ? info.copy_setter : info.mutable_borrow && ops && ops->copy_assign,
      info.has_setter ? info.move_setter : info.mutable_borrow && ops && ops->move_assign,
      info.has_setter};
  return binding;
}

template <bool Mutable>
basic_value_ref<Mutable>
property_binding::bind_host(typename basic_value_ref<Mutable>::host_ref host) const {
  if (!host || !host.get_type().same_context_type(owner_))
    return {};
  auto* address = host.data();
  if (!base_path_.empty()) {
    for (const auto& cast : base_path_)
      if constexpr (Mutable)
        address = cast.mutable_upcast(address);
      else
        address = cast.const_upcast(address);
  } else if (!owner_.same_context_type(declaring_)) {
    // 可变的旧注册表没有冻结索引，按当前登记的继承关系定位。
    address =
        detail::type_access::registry_of(owner_)->upcast(owner_.id(), declaring_.id(), address);
  }
  if (!address)
    return {};
  auto object = detail::any_ref_access::from_erased(declaring_, address);
  return basic_value_ref<Mutable>::locate(
      value_type_,
      property_location<decltype(object)>{record_, value_type_, object, host.data(), permissions_});
}

value_ref property_binding::bind(any_ref host) const { return bind_host<true>(host); }

const_value_ref property_binding::bind(const_any_ref host) const { return bind_host<false>(host); }

value_ref property::bind(any_ref host) const {
  auto binding = property_binding::compile(host.get_type(), *this);
  return binding ? binding->bind(host) : value_ref{};
}

const_value_ref property::bind(const_any_ref host) const {
  auto binding = property_binding::compile(host.get_type(), *this);
  return binding ? binding->bind(host) : const_value_ref{};
}

} // namespace caors::meta

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property.h"
#include "caors/meta/detail/property/record.h"
#include "caors/meta/detail/type_access.h"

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

property_permissions detail::property_record::permissions(type native) const noexcept {
  const auto* storage = native.storage_ops();
  const auto* ops = native.native_ops();
  const bool setter = ops_->set_copy || ops_->set_move;
  return {ops_->borrow_const ? storage && storage->copy_construct : ops_->read != nullptr,
          ops_->borrow_const != nullptr,
          mutable_borrow_,
          setter ? ops_->set_copy != nullptr : mutable_borrow_ && ops && ops->copy_assign,
          setter ? ops_->set_move != nullptr : mutable_borrow_ && ops && ops->move_assign,
          setter};
}

result<property_permissions> property::permissions() const noexcept {
  if (path_ && !path_->castable)
    return unexpected{error{registration_errc::invalid_type}};
  const auto native = get_type();
  const auto* registry = detail::type_access::registry_of(owner_);
  if (!registry || !native || detail::type_access::registry_of(native) != registry ||
      !property_->is_instance())
    return unexpected{error{registration_errc::invalid_field}};
  return property_->permissions(native);
}

template <bool Mutable>
basic_value_ref<Mutable> property::bind_host(typename basic_value_ref<Mutable>::host_ref host) const {
  const auto* registry = detail::type_access::registry_of(owner_);
  if (!host || !registry || detail::type_access::registry_of(host.get_type()) != registry)
    return {};
  const auto native = get_type();
  if (!native || detail::type_access::registry_of(native) != registry || !property_->is_instance())
    return {};

  auto* address = host.data();
  if (!owner_.same_context_type(host.get_type())) {
    if (registry->frozen()) {
      const auto* state = detail::registry_access::state(*registry);
      const auto* path = path_;
      if (!path || path->host != host.get_type().id()) {
        const auto* field = state->find_property(host.get_type().id(), name());
        if (!field || field->member != property_)
          return {};
        path = field;
      }
      if (!path->castable)
        return {};
      for (const auto& cast : state->cast_path(*path)) {
        if constexpr (Mutable)
          address = cast.mutable_upcast(address);
        else
          address = cast.const_upcast(address);
      }
    } else {
      address = registry->upcast(host.get_type().id(), owner_.id(), address);
    }
  }
  if (!address)
    return {};
  auto object = detail::any_ref_access::from_erased(owner_, address);
  return basic_value_ref<Mutable>::locate(
      native, property_location<decltype(object)>{property_, native, object, host.data(),
                                                  property_->permissions(native)});
}

value_ref property::bind(any_ref host) const { return bind_host<true>(host); }

const_value_ref property::bind(const_any_ref host) const { return bind_host<false>(host); }

} // namespace caors::meta

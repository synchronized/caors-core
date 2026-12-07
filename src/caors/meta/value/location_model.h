// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/value/value_ref.h"

namespace caors::meta::detail {

inline result<void> written(bool success) {
  if (!success)
    return unexpected{error{registration_errc::invalid_field}};
  return {};
}

inline bool contains_host(const any& owner, const void* host) {
  const auto address = reinterpret_cast<std::uintptr_t>(host);
  const auto start = reinterpret_cast<std::uintptr_t>(owner.data());
  return address >= start && address - start < owner.size();
}

template <typename Ref> struct direct_location {
  Ref target;

  location_access access() const {
    const auto* storage = target.get_type().storage_ops();
    const auto* native = target.get_type().native_ops();
    const bool mut = target.writable();
    return {target.valid(),
            storage && storage->copy_construct,
            target.valid(),
            mut,
            mut && native && native->copy_assign,
            mut && native && native->move_assign};
  }
  bool aliases_owner(const any& owner) const { return contains_host(owner, target.data()); }
  const_any_ref borrow_const() const { return target; }
  any_ref borrow_mutable() const { return target; }
  result<any> read(caors::memory::memory_resource* r) const {
    return any::copy_from_raw(target.get_type(), target.data(), r);
  }
  result<void> write_copy(const const_any_ref& source) const {
    const auto* native = target.get_type().native_ops();
    return written(target.data() == source.data() ||
                   native->copy_assign(target.data(), source.data()));
  }
  result<void> write_move(any& source) const {
    const auto* native = target.get_type().native_ops();
    return written(native->move_assign(target.data(), source.data()));
  }
};

template <typename Address> struct located_element {
  Address address;
  location_access access() const {
    if constexpr (std::is_same_v<decltype(address.host), any_ref>) {
      if (auto target = address.template current<true>())
        return direct_location<decltype(target)>{target}.access();
    }
    return direct_location<const_any_ref>{address.template current<false>()}.access();
  }
  const_any_ref borrow_const() const { return address.template current<false>(); }
  any_ref borrow_mutable() const { return address.template current<true>(); }
  bool aliases_owner(const any& owner) const {
    return contains_host(owner, address.host.data()) ||
           owner.data() == address.template current<false>().data();
  }
  result<any> read(caors::memory::memory_resource* r) const {
    return direct_location<const_any_ref>{address.template current<false>()}.read(r);
  }
  result<void> write_copy(const const_any_ref& source) const {
    auto target = address.template current<true>();
    if (!target.data())
      return written(false);
    return direct_location<decltype(target)>{target}.write_copy(source);
  }
  result<void> write_move(any& source) const {
    auto target = address.template current<true>();
    if (!target.data())
      return written(false);
    return direct_location<decltype(target)>{target}.write_move(source);
  }
};

} // namespace caors::meta::detail

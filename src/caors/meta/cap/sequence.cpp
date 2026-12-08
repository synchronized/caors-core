// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/sequence.h"
#include "../value/location_model.h"
#include "caors/meta/cap/sequence/visit.h"
#include "caors/meta/cap/sequence_identity.h"
#include "caors/meta/detail/type/access.h"

namespace caors::meta::cap {

namespace {
template <typename Ref> struct indexed_address {
  Ref host;
  type element;
  const cap::sequence_ops* sequence;
  const cap::sequence_identity_ops* identity;
  std::size_t index;
  identity::guid id;

  std::optional<std::size_t> position() const {
    if (!host.valid())
      return {};
    return identity ? identity->find_index(host.data(), id) : std::optional{index};
  }

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    auto at = position();
    if (!at)
      return {};
    if constexpr (Write) {
      auto* value =
          sequence->mutable_element ? sequence->mutable_element(host.data(), *at) : nullptr;
      return meta::detail::any_ref_access::from_erased(element, value);
    } else {
      return meta::detail::any_ref_access::from_erased(element,
                                                       sequence->element(host.data(), *at));
    }
  }
};

template <typename Ref> struct proxy_location {
  indexed_address<Ref> address;

  location_access access() const {
    auto at = address.position();
    const bool available = at && *at < address.sequence->size(address.host.data());
    const bool writable = available && address.host.writable() && address.sequence->write_proxy;
    const auto* storage = address.element.storage_ops();
    return {available, available && storage && storage->copy_construct, false, false, writable,
            false};
  }
  const_any_ref borrow_const() const { return {}; }
  any_ref borrow_mutable() const { return {}; }
  bool aliases_owner(const any& owner) const {
    return meta::detail::contains_host(owner, address.host.data());
  }
  result<any> read(caors::memory::memory_resource* resource) const {
    any copy;
    auto at = address.position();
    if (!at ||
        !cap::detail::visit_sequence_element(
            *address.sequence, address.host.data(), *at,
            [&](const void* p) { copy = any::copy_from_raw(address.element, p, resource); }) ||
        !copy)
      return unexpected{error{registration_errc::invalid_field}};
    return copy;
  }
  result<void> write_copy(const const_any_ref& source) const {
    auto at = address.position();
    return meta::detail::written(
        at && address.host.writable() && address.sequence->write_proxy &&
        address.sequence->write_proxy(address.host.data(), *at, source.data()));
  }
  result<void> write_move(any& source) const { return write_copy(source.borrow_const()); }
};

template <cap::access A>
basic_value_ref<A == cap::access::read_write>
locate_element(basic_any_ref<A> host, const binding<sequence>* sequence,
               const binding<sequence_identity>* identity, std::size_t index, identity::guid id) {
  using host_ref = basic_any_ref<A>;
  using ref = basic_value_ref<A == cap::access::read_write>;
  if (!host.valid() || !sequence || (id && !identity))
    return {};
  auto element = sequence->data.element_type(host.get_type());
  if (!element || meta::detail::type_access::registry_of(element) !=
                      meta::detail::type_access::registry_of(host.get_type()))
    return {};
  indexed_address<host_ref> address{
      host, element, &sequence->ops, identity ? &identity->ops : nullptr, index, id};
  if (sequence->ops.read_proxy)
    return ref::locate(element, proxy_location<host_ref>{std::move(address)});
  return ref::locate(element,
                     meta::detail::located_element<indexed_address<host_ref>>{std::move(address)});
}

} // namespace

template <cap::access A>
basic_value_ref<A == cap::access::read_write> sequence_view<A>::at(std::size_t index) const {
  return locate_element(this->host_, this->binding_, nullptr, index, {});
}

template CAORS_API const_value_ref
sequence_view<cap::access::read_only>::at(std::size_t index) const;
template CAORS_API value_ref sequence_view<cap::access::read_write>::at(std::size_t index) const;

template <cap::access A>
basic_value_ref<A == cap::access::read_write>
sequence_identity_view<A>::find(caors::identity::guid id) const {
  if (!id || !this->valid())
    return {};
  return locate_element(this->host_, sequence_, this->binding_, 0, id);
}

template CAORS_API const_value_ref
sequence_identity_view<cap::access::read_only>::find(caors::identity::guid id) const;
template CAORS_API value_ref
sequence_identity_view<cap::access::read_write>::find(caors::identity::guid id) const;

} // namespace caors::meta::cap

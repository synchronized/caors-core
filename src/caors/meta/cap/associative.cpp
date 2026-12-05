// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/associative.h"
#include "../value/location_model.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap {

namespace {
template <typename Ref> struct mapped_address {
  Ref host;
  type element;
  const cap::associative_ops* ops;
  key_step key;

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    if (!host.valid())
      return {};
    if constexpr (Write) {
      auto* value = ops->find_mutable ? ops->find_mutable(host.data(), key.ref().data()) : nullptr;
      return meta::detail::any_ref_access::from_erased(element, value);
    } else {
      return meta::detail::any_ref_access::from_erased(element,
                                                       ops->find(host.data(), key.ref().data()));
    }
  }
};

} // namespace

template <cap::access A>
basic_value_ref<A == cap::access::read_write> associative_view<A>::find(const key_step& key) const {
  using host_ref = basic_any_ref<A>;
  using ref = basic_value_ref<A == cap::access::read_write>;
  const auto& host = this->host_;
  const auto* binding = this->binding_;
  if (!binding || !host.valid() || !key.ref() ||
      !binding->data.key_type(host.get_type()).same_context_type(key.ref().get_type()))
    return {};
  auto element = binding->data.mapped_type(host.get_type());
  if (!element || meta::detail::type_access::registry_of(element) !=
                      meta::detail::type_access::registry_of(host.get_type()))
    return {};
  return ref::locate(element, meta::detail::located_element<mapped_address<host_ref>>{
                                  {host, element, &binding->ops, key}});
}

template CAORS_API const_value_ref
associative_view<cap::access::read_only>::find(const key_step& key) const;
template CAORS_API value_ref
associative_view<cap::access::read_write>::find(const key_step& key) const;

} // namespace caors::meta::cap

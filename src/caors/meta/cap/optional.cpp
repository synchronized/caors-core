// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/optional.h"
#include "../value/location_model.h"
#include "caors/meta/detail/type/access.h"

namespace caors::meta::cap {

namespace {
template <typename Ref> struct optional_address {
  Ref host;
  type element;
  const cap::optional_ops* ops;

  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    const void* data = host.data();
    if (!data || !ops->has_value(data))
      return {};
    if constexpr (Write) {
      auto* value = ops->mutable_value ? ops->mutable_value(host.data()) : nullptr;
      return meta::detail::any_ref_access::from_erased(element, value);
    } else {
      return meta::detail::any_ref_access::from_erased(element, ops->value(data));
    }
  }
};

} // namespace

template <cap::access A>
basic_value_ref<A == cap::access::read_write> optional_view<A>::value() const {
  using host_ref = basic_any_ref<A>;
  using ref = basic_value_ref<A == cap::access::read_write>;
  const auto& host = this->host_;
  const auto* binding = this->binding_;
  if (!binding || !host.valid())
    return {};
  const auto element = binding->data.value_type(host.get_type());
  if (!element || meta::detail::type_access::registry_of(element) !=
                      meta::detail::type_access::registry_of(host.get_type()))
    return {};
  return ref::locate(element, meta::detail::located_element<optional_address<host_ref>>{
                                  {host, element, &binding->ops}});
}

template CAORS_API const_value_ref optional_view<cap::access::read_only>::value() const;
template CAORS_API value_ref optional_view<cap::access::read_write>::value() const;

} // namespace caors::meta::cap

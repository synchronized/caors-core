// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/variant.h"
#include "../value/location_model.h"
#include "caors/meta/detail/type/access.h"

namespace caors::meta::cap {

namespace {
template <typename Ref> struct variant_address {
  Ref host;
  type element;
  const cap::variant_ops* ops;
  std::size_t index;
  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    if (!host.valid() || ops->index(host.data()) != index)
      return {};
    if constexpr (Write) {
      auto* value = ops->value ? ops->value(host.data(), index) : nullptr;
      return meta::detail::any_ref_access::from_erased(element, value);
    } else {
      return meta::detail::any_ref_access::from_erased(element,
                                                       ops->value_const(host.data(), index));
    }
  }
};

} // namespace

template <cap::access A>
basic_value_ref<A == cap::access::read_write>
variant_view<A>::alternative(std::size_t index) const {
  using host_ref = basic_any_ref<A>;
  using ref = basic_value_ref<A == cap::access::read_write>;
  const auto& host = this->host_;
  const auto* binding = this->binding_;
  if (!binding || !host.valid() || index >= binding->data.count)
    return {};
  auto element = binding->data.alternative_type(host.get_type(), index);
  if (!element || meta::detail::type_access::registry_of(element) !=
                      meta::detail::type_access::registry_of(host.get_type()))
    return {};
  return ref::locate(element, meta::detail::located_element<variant_address<host_ref>>{
                                  {host, element, &binding->ops, index}});
}

template CAORS_API const_value_ref
variant_view<cap::access::read_only>::alternative(std::size_t index) const;
template CAORS_API value_ref
variant_view<cap::access::read_write>::alternative(std::size_t index) const;

} // namespace caors::meta::cap

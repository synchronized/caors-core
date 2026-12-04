// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/owned_object.h"
#include "../value/location_model.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap {

namespace {
template <cap::access A> struct owned_address {
  basic_any_ref<A> host;
  cap::owned_object_view<A> owner;
  type element;
  template <bool Write> std::conditional_t<Write, any_ref, const_any_ref> current() const {
    auto object = [&] {
      if constexpr (Write)
        return owner.object();
      else
        return owner.as_const().object();
    }();
    return element.same_context_type(object.get_type()) ? object : decltype(object){};
  }
};

} // namespace

template <cap::access A>
basic_value_ref<A == cap::access::read_write> owned_object_view<A>::locate(type_id actual) const {
  auto element = dynamic_type();
  if (!element || element.id() != actual)
    return {};
  using ref = basic_value_ref<A == cap::access::read_write>;
  return ref::locate(
      element, meta::detail::located_element<owned_address<A>>{{this->host_, *this, element}});
}

template CAORS_API const_value_ref
owned_object_view<cap::access::read_only>::locate(type_id actual) const;
template CAORS_API value_ref
owned_object_view<cap::access::read_write>::locate(type_id actual) const;

} // namespace caors::meta::cap

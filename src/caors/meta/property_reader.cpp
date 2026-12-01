// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property_reader.h"
#include "caors/meta/detail/property_access.h"
#include "caors/meta/detail/property_record.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta {

result<property_reader> property_reader::bind(const registry_ref& registry, const type& owner,
                                              string_name name) {
  if (!registry.owns(owner))
    return unexpected{error{registration_errc::invalid_type}};
  property_reader reader;
  reader.property_ = owner.find_property(name, member_search::local_only);
  const auto* data = detail::property_access::data_of(reader.property_);
  if (!data)
    return unexpected{error{registration_errc::invalid_field}};
  const auto storage = data->storage_info(detail::type_access::registry_of(owner));
  if ((storage.kind != detail::property_storage_kind::member &&
       storage.kind != detail::property_storage_kind::accessor) ||
      !registry.owns(storage.value_type))
    return unexpected{error{registration_errc::invalid_field}};
  reader.owner_ = owner;
  reader.value_type_ = storage.value_type;
  reader.const_borrow_ = storage.const_borrow;
  return reader;
}

bool property_reader::accepts(const any_ref& object) const noexcept {
  const auto actual = object.get_type();
  return object && owner_ && actual.id() == owner_.id() &&
         detail::type_access::registry_of(actual) == detail::type_access::registry_of(owner_);
}

any_ref property_reader::borrow(const any_ref& object) const {
  if (!const_borrow_ || !accepts(object))
    return {};
  const auto* data = detail::property_access::data_of(property_);
  return detail::any_ref_access::from_erased(value_type_, data->data(object.data()), false);
}

any property_reader::read(const any_ref& object) const {
  if (const_borrow_ || !accepts(object))
    return {};
  return detail::property_access::data_of(property_)->get_value(object.data(), value_type_);
}

} // namespace caors::meta

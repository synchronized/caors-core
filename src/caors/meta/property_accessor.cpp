// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/property_accessor.h"

#include "caors/meta/detail/property/record.h"

namespace caors::meta {

bool property_accessor::valid() const noexcept { return state_ != nullptr && value_type_.valid(); }

const_any_ref property_accessor::get_ref(const void* object) const {
  if (valid() && member_ && object != nullptr) {
    const auto* bytes = static_cast<const unsigned char*>(object);
    return detail::any_ref_access::from_erased(value_type_, bytes + offset_);
  }
  const auto* data = static_cast<const detail::property_record*>(state_);
  return valid() ? detail::any_ref_access::from_erased(value_type_, data->data(object))
                 : const_any_ref{};
}

any_ref property_accessor::get_ref(void* object) const {
  if (valid() && member_ && object != nullptr) {
    auto* bytes = static_cast<unsigned char*>(object);
    return writable_ ? detail::any_ref_access::from_erased(value_type_, bytes + offset_)
                     : any_ref{};
  }
  const auto* data = static_cast<const detail::property_record*>(state_);
  return valid() ? detail::any_ref_access::from_erased(value_type_, data->mutable_data(object))
                 : any_ref{};
}

property_accessor compile_property_accessor(const property& source) noexcept {
  if (!source.valid()) {
    return {};
  }

  const auto& record = *source.property_;
  return property_accessor{&record, source.get_type(), record.offset,
                           record.kind == detail::property_storage_kind::member, record.writable()};
}

} // namespace caors::meta

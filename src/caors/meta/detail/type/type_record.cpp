// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type/type_record.h"
#include "caors/containers/vector.h"
#include "caors/meta/detail/construction/construction_record.h"
#include "caors/meta/error.h"

#include "caors/memory/resource.h"
#include "caors/meta/detail/property/property_record.h"
#include "type_details.h"

#include "caors/meta/detail/type/descriptor.h"
#include <algorithm>
#include <utility>

namespace caors::meta::detail {

result<type_record_ptr> make_type_record(const type_descriptor* native, string_name name,
                                         stable_type_id stable, memory_resource* resource) {
  if (!native)
    return unexpected{error{registration_errc::invalid_type}};
  auto resolved = native->resolve_name(name);
  if (!resolved)
    return unexpected{resolved.error()};
  const auto& original = native->native_record;
  if (stable && original.stable_id && stable != original.stable_id)
    return unexpected{error{registration_errc::inconsistent_type}};
  if (!stable)
    stable = original.stable_id;
  if (!resource)
    resource = &caors::default_resource();
  return type_record_ptr{caors::make<type_record>(resource, type_record::allocation_key{}, native,
                                                  original.id, *resolved, stable, resource)};
}

void type_record_deleter::operator()(type_record* record) const noexcept {
  if (!record)
    return;
  auto* resource = record->resource_;
  caors::destroy(record->details_, resource);
  caors::destroy(record, resource);
}

std::span<const parent_cast_ops> type_record::bases() const noexcept {
  return details_ ? std::span<const parent_cast_ops>{details_->bases}
                  : std::span<const parent_cast_ops>{};
}

error type_record::validate() const noexcept {
  if (!id || !name || !descriptor)
    return registration_errc::invalid_type;
  for (const auto& base : bases()) {
    if (!base.parent || ((base.const_upcast == nullptr) != (base.mutable_upcast == nullptr)))
      return registration_errc::invalid_type;
  }
  return members_valid() ? error{} : error{registration_errc::invalid_type};
}

bool type_record::members_valid() const noexcept {
  const type_details* value = details_;
  if (value == nullptr) {
    return true;
  }

  for (const property_record& property : value->properties) {
    if (!property.valid()) {
      return false;
    }
  }

  if (value->methods && !value->methods->valid())
    return false;

  for (const nested_type_record& nested_type : value->nested_types) {
    if (!nested_type.valid()) {
      return false;
    }
  }

  for (const cap::detail::capability_data& capability : value->capabilities) {
    if (!capability.valid()) {
      return false;
    }
  }

  return true;
}

std::span<const construction_record> type_record::construction_records() const noexcept {
  return details_ ? std::span<const construction_record>{details_->construction_records}
                  : std::span<const construction_record>{};
}

const metadata_set& type_record::metadata() const noexcept {
  return details_ ? details_->metadata : empty_metadata_set();
}

std::span<const property_record> type_record::properties() const noexcept {
  return details_ ? std::span<const property_record>{details_->properties}
                  : std::span<const property_record>{};
}

const property_record* type_record::find_property(caors::string_name property_name) const noexcept {
  if (!property_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const property_record& property : value->properties) {
    if (property.name == property_name) {
      return &property;
    }
  }

  return nullptr;
}

std::span<const overload_set_record> type_record::methods() const noexcept {
  return details_ && details_->methods ? details_->methods->groups()
                                       : std::span<const overload_set_record>{};
}

const overload_set_record*
type_record::find_overloads(caors::string_name method_name) const noexcept {
  if (!method_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const overload_set_record& overload_set : methods()) {
    if (overload_set.name() == method_name) {
      return &overload_set;
    }
  }

  return nullptr;
}

std::span<const nested_type_record> type_record::nested_types() const noexcept {
  return details_ ? std::span<const nested_type_record>{details_->nested_types}
                  : std::span<const nested_type_record>{};
}

const nested_type_record*
type_record::find_nested_type(caors::string_name nested_name) const noexcept {
  if (!nested_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const nested_type_record& nested_type : value->nested_types) {
    if (nested_type.name == nested_name) {
      return &nested_type;
    }
  }

  return nullptr;
}

bool type_record::contains_nested_type(type_id nested_id) const noexcept {
  if (!nested_id) {
    return false;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return false;
  }
  for (const nested_type_record& nested_type : value->nested_types) {
    if (nested_type.nested_type == nested_id) {
      return true;
    }
  }

  return false;
}

const void* type_record::find_capability(type_id key) const noexcept {
  if (!key) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const cap::detail::capability_data& capability : value->capabilities) {
    if (capability.key == key) {
      return capability.data;
    }
  }

  return nullptr;
}

bool type_record::contains_capability(type_id key) const noexcept {
  return find_capability(key) != nullptr;
}

} // namespace caors::meta::detail

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type_record.h"
#include "caors/containers/vector.h"
#include "caors/meta/detail/construction_record.h"
#include "caors/meta/error.h"

#include "caors/memory/resource.h"
#include "caors/meta/detail/property_record.h"
#include "type_details.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace caors::meta::detail {

type_record::type_record(type_id type_key, string_name type_name, caors::memory_resource* resource)
    : type_header{nullptr, this}, id(type_key), name(type_name),
      resource_(resource != nullptr ? resource : &caors::default_resource()) {}

type_record::type_record(type_record&& other) noexcept
    : type_header{other.descriptor, this}, id(other.id), name(other.name),
      stable_id(other.stable_id), resource_(other.resource_),
      details_(std::exchange(other.details_, nullptr)) {}

type_record& type_record::operator=(type_record&& other) noexcept {
  if (this != &other) {
    if (details_ != nullptr) {
      caors::destroy(details_, resource_);
    }
    id = other.id;
    name = other.name;
    stable_id = other.stable_id;
    descriptor = other.descriptor;
    resource_ = other.resource_;
    details_ = std::exchange(other.details_, nullptr);
  }
  return *this;
}

type_record::~type_record() {
  if (details_ != nullptr) {
    caors::destroy(details_, resource_);
  }
}

void type_record::rebind_resource(caors::memory_resource* resource) {
  caors::memory_resource* resolved = resource != nullptr ? resource : &caors::default_resource();
  if (resolved == resource_) {
    return;
  }

  if (details_ == nullptr) {
    resource_ = resolved;
    return;
  }

  auto replacement = caors::make_unique<type_details>(resolved, resolved);
  replacement->bases = details_->bases;

  // 条目容器使用目标资源，擦除载荷保留原有资源和移动语义。
  auto& source = details_->annotations;
  auto& target = replacement->annotations;
  target.entries_.reserve(source.entries_.size());
  replacement->properties.reserve(details_->properties.size());
  replacement->methods.reserve(details_->methods.size());
  replacement->nested_types.reserve(details_->nested_types.size());
  replacement->capabilities.reserve(details_->capabilities.size());
  replacement->construction_records.reserve(details_->construction_records.size());
  replacement->properties.insert(replacement->properties.end(),
                                 std::make_move_iterator(details_->properties.begin()),
                                 std::make_move_iterator(details_->properties.end()));
  replacement->methods.insert(replacement->methods.end(),
                              std::make_move_iterator(details_->methods.begin()),
                              std::make_move_iterator(details_->methods.end()));

  replacement->nested_types.insert(replacement->nested_types.end(),
                                   std::make_move_iterator(details_->nested_types.begin()),
                                   std::make_move_iterator(details_->nested_types.end()));
  replacement->capabilities.insert(replacement->capabilities.end(),
                                   std::make_move_iterator(details_->capabilities.begin()),
                                   std::make_move_iterator(details_->capabilities.end()));

  replacement->construction_records.insert(
      replacement->construction_records.end(),
      std::make_move_iterator(details_->construction_records.begin()),
      std::make_move_iterator(details_->construction_records.end()));
  for (auto& entry : source.entries_)
    target.entries_.push_back(std::move(entry));
  caors::destroy(details_, resource_);
  details_ = replacement.release();
  resource_ = resolved;
}

type_details& type_record::ensure_details() {
  if (details_ == nullptr) {
    details_ = caors::make<type_details>(resource_, resource_);
  }
  return *details_;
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

  for (const overload_set_record& overload_set : value->methods) {
    if (!overload_set.valid()) {
      return false;
    }
  }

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
  return details_ ? details_->annotations : empty_metadata_set();
}

std::span<const property_record> type_record::properties() const noexcept {
  return details_ ? std::span<const property_record>{details_->properties}
                  : std::span<const property_record>{};
}

const property_record* type_record::find_property_ptr(caors::string_name property_name) const noexcept {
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
  return details_ ? std::span<const overload_set_record>{details_->methods}
                  : std::span<const overload_set_record>{};
}

const overload_set_record* type_record::find_method_ptr(caors::string_name method_name) const noexcept {
  if (!method_name) {
    return nullptr;
  }

  const type_details* value = details_;
  if (value == nullptr) {
    return nullptr;
  }
  for (const overload_set_record& overload_set : value->methods) {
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
type_record::find_nested_type_ptr(caors::string_name nested_name) const noexcept {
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

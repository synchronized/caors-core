// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/vector.h"
#include "caors/meta/detail/construction/construction_record.h"
#include "caors/meta/detail/type/descriptor.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/error.h"

#include "../method/registration.h"
#include "../type/type_details.h"
#include "caors/memory/resource.h"
#include "caors/meta/detail/property/property_record.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace caors::meta::detail {

error type_record::add_base(parent_cast_ops base) {
  if (!base.parent)
    return registration_errc::invalid_type;
  auto& entries = ensure_details().bases;
  if (std::ranges::find(entries, base.parent, &parent_cast_ops::parent) != entries.end())
    return registration_errc::duplicate_component;
  entries.push_back(base);
  return {};
}

error type_record::set_static_data(const type_descriptor* fallback) noexcept {
  if (!fallback || fallback->native_record.id != id) {
    return {registration_errc::invalid_type};
  }

  auto resolved = fallback->resolve_name(name);
  if (!resolved)
    return resolved.error();
  name = *resolved;

  if (stable_id && fallback->native_record.stable_id &&
      stable_id != fallback->native_record.stable_id) {
    return {registration_errc::inconsistent_type};
  }
  if (!stable_id) {
    stable_id = fallback->native_record.stable_id;
  }

  descriptor = fallback;
  return {};
}

metadata_set& type_record::construction_metadata(std::size_t index) {
  return details_->construction_records.at(index).metadata_;
}

result<std::size_t> type_record::add_construction(construction_record&& signature) {
  auto& entries = ensure_details().construction_records;
  for (const auto& entry : entries) {
    if (entry.source_ != signature.source_)
      continue;
    // 工厂以具体函数的调用入口区分，构造函数以参数类型及传递方式区分。
    const bool duplicate = entry.source_ == construction_source::factory
                               ? entry.invoke_ == signature.invoke_
                               : std::ranges::equal(entry.parameters_, signature.parameters_);
    if (duplicate)
      return unexpected{error{registration_errc::duplicate_component}};
  }
  const auto index = entries.size();
  signature.index_ = index;
  entries.push_back(std::move(signature));
  return index;
}

metadata_set& type_record::annotations() { return ensure_details().annotations; }

property_record* type_record::mutable_find_property_ptr(caors::string_name property_name) noexcept {
  if (!property_name) {
    return nullptr;
  }

  for (property_record& property : ensure_details().properties) {
    if (property.name == property_name) {
      return &property;
    }
  }

  return nullptr;
}

property_record& type_record::property_at(std::size_t index) {
  return details_->properties.at(index);
}

result<std::size_t> type_record::add_property(property_record property) {
  if (!property.valid())
    return unexpected{error{registration_errc::invalid_field}};
  if (find_property_ptr(property.name))
    return unexpected{error{registration_errc::duplicate_field}};
  auto& entries = ensure_details().properties;
  entries.push_back(std::move(property));
  return entries.size() - 1;
}

method_record& type_record::method_at(method_position position) {
  return *details_->methods.at(position.group).mutable_overload_at(position.overload);
}

result<method_position> type_record::add_method_overload(method_record method) {
  if (!method.valid())
    return unexpected{error{registration_errc::invalid_field}};
  auto position = register_overload(ensure_details().methods, std::move(method));
  if (!position)
    return unexpected{error{registration_errc::duplicate_method}};
  return *position;
}

error type_record::add_nested_type(nested_type_record nested_type) {
  if (!nested_type.valid()) {
    return {registration_errc::invalid_type};
  }

  if (find_nested_type_ptr(nested_type.name) != nullptr) {
    return {registration_errc::duplicate_name};
  }

  if (contains_nested_type(nested_type.nested_type)) {
    return {registration_errc::duplicate_id};
  }

  ensure_details().nested_types.push_back(std::move(nested_type));
  return {};
}

error type_record::add_owned_capability(
    type_id key, caors::unique_ptr<cap::detail::owned_capability_base> capability) {
  if (!key || capability == nullptr || capability->data() == nullptr) {
    return {registration_errc::invalid_argument};
  }

  if (contains_capability(key)) {
    return {registration_errc::duplicate_component};
  }

  cap::detail::capability_data data{};
  data.key = key;
  data.data = capability->data();
  data.owned = std::move(capability);
  ensure_details().capabilities.push_back(std::move(data));
  return {};
}

} // namespace caors::meta::detail

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/vector.h"
#include "caors/meta/detail/construction/construction_record.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/error.h"
#include "caors/meta/registration/detail/type_draft_base.h"
#include "type_editor.h"

#include "../type/type_details.h"
#include "caors/memory/resource.h"
#include "caors/meta/detail/property/property_record.h"

#include <algorithm>
#include <exception>
#include <utility>

namespace caors::meta::detail {

type_details& type_details::ensure(type_record& record) {
  if (!record.resource_)
    std::terminate();
  if (!record.details_)
    record.details_ = caors::make<type_details>(record.resource_, record.resource_);
  return *record.details_;
}

error type_draft_base::add_base(parent_cast_ops base) {
  if (!base.parent)
    return registration_errc::invalid_type;
  auto& entries = type_details::ensure(*pending_).bases;
  if (std::ranges::find(entries, base.parent, &parent_cast_ops::parent) != entries.end())
    return registration_errc::duplicate_component;
  entries.push_back(base);
  return {};
}

construction_record& type_draft_base::construction_at(construction_index index) {
  return pending_->details_->constructions.at(index);
}

result<construction_index> type_draft_base::add_construction(construction_record&& signature) {
  auto& entries = type_details::ensure(*pending_).constructions;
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

metadata_set& type_draft_base::ensure_metadata() {
  return type_details::ensure(*pending_).metadata;
}

property_record& type_draft_base::property_at(property_index index) {
  return pending_->details_->properties.at(index);
}

result<property_index> type_draft_base::add_property(property_record property) {
  if (!property.valid())
    return unexpected{error{registration_errc::invalid_field}};
  if (pending_->find_property(property.name))
    return unexpected{error{registration_errc::duplicate_field}};
  auto& entries = type_details::ensure(*pending_).properties;
  entries.push_back(std::move(property));
  return entries.size() - 1;
}

method_record& type_draft_base::method_at(method_index position) {
  return pending_->details_->methods->at(position);
}

result<method_index> type_draft_base::add_method(method_record method) {
  if (!method.valid())
    return unexpected{error{registration_errc::invalid_field}};
  auto& store = type_details::ensure(*pending_).methods;
  if (!store)
    store = caors::make_unique<method_store>(pending_->resource(), pending_->resource());
  return store->add(std::move(method));
}

error type_draft_base::add_nested_type(nested_type_record nested_type) {
  if (!nested_type.valid()) {
    return {registration_errc::invalid_type};
  }

  if (pending_->find_nested_type(nested_type.name) != nullptr) {
    return {registration_errc::duplicate_name};
  }

  if (pending_->contains_nested_type(nested_type.nested_type)) {
    return {registration_errc::duplicate_id};
  }

  type_details::ensure(*pending_).nested_types.push_back(std::move(nested_type));
  return {};
}

error type_draft_base::add_owned_capability(
    type_id key, caors::unique_ptr<cap::detail::owned_capability_base> capability) {
  const auto* data = capability ? capability->data() : nullptr;
  return type_editor{*pending_}.add_capability({key, data, std::move(capability)});
}

property_record* type_editor::find_property(string_name property) noexcept {
  if (!property || !record_.details_)
    return nullptr;
  auto& properties = record_.details_->properties;
  auto it = std::ranges::find(properties, property, &property_record::name);
  return it == properties.end() ? nullptr : &*it;
}

error type_editor::append_metadata(metadata_set& target, metadata_entry&& entry) {
  auto& entries = target.entries_;
  if (std::ranges::find(entries, entry.id, &metadata_entry::id) != entries.end())
    return registration_errc::duplicate_component;
  entries.push_back(std::move(entry));
  return {};
}

error type_editor::add_metadata(metadata_entry&& entry) {
  return append_metadata(type_details::ensure(record_).metadata, std::move(entry));
}

error type_editor::add_property_metadata(string_name property, metadata_entry&& entry) {
  auto* member = find_property(property);
  if (!member)
    return registration_errc::invalid_field;
  return append_metadata(member->ensure_metadata(), std::move(entry));
}

error type_editor::add_capability(cap::detail::capability_data&& binding) {
  if (!binding.valid() || !binding.owned || binding.owned->data() != binding.data)
    return registration_errc::invalid_argument;
  if (record_.contains_capability(binding.key))
    return registration_errc::duplicate_component;
  type_details::ensure(record_).capabilities.push_back(std::move(binding));
  return {};
}

void type_editor::undo_metadata(string_name property, metadata_entry& entry) noexcept {
  auto& target =
      property ? find_property(property)->existing_metadata() : record_.details_->metadata;
  entry = std::move(target.entries_.back());
  target.entries_.pop_back();
}

void type_editor::undo_capability(cap::detail::capability_data& binding) noexcept {
  auto& bindings = record_.details_->capabilities;
  binding = std::move(bindings.back());
  bindings.pop_back();
}

} // namespace caors::meta::detail

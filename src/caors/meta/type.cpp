// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/type.h"
#include "detail/method/overload_set_record.h"
#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type/resolve_native_type.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/method.h"
#include "caors/meta/native_type_ops.h"
#include "caors/meta/property.h"
#include "caors/meta/registry.h"
#include "detail/method/access.h"
#include "detail/property/access.h"
#include "detail/query/member_query.h"

namespace caors::meta {
bool type::valid() const noexcept { return record_ != nullptr; }

const caors::storage_ops* type::storage_ops() const noexcept {
  return record_ ? record_->descriptor->storage : nullptr;
}

const native_type_ops* type::native_ops() const noexcept {
  return record_ ? &record_->descriptor->native : nullptr;
}

std::size_t type::size() const noexcept { return record_ ? record_->descriptor->size : 0; }

std::size_t type::alignment() const noexcept {
  return record_ ? record_->descriptor->alignment : 0;
}

bool type::value_constructible() const noexcept {
  const auto* native = native_ops();
  return storage_ops() && native && native->value_construct;
}

type_id type::id() const noexcept { return record_ ? record_->id : type_id{}; }

caors::string_name type::name() const noexcept {
  if (!record_)
    return {};
  if (record_->name)
    return record_->name;
  return record_->descriptor->resolve_name({}).value_or(caors::string_name{});
}

stable_type_id type::stable_id() const noexcept {
  return record_ ? record_->stable_id : stable_type_id{};
}

type detail::project_member(type owner, const parent_cast_ops* first, std::size_t i) {
  const auto* registry = type_access::registry_of(owner);
  return registry ? registry->find_type(first[i].parent) : type{};
}

base_range type::bases() const noexcept {
  const auto* record = detail::type_access::registered_record_of(*this);
  return record ? base_range{*this, record->bases()} : base_range{};
}

cap::scalar_kind type::scalar() const noexcept {
  const auto* binding = cap::detail::selected_binding<cap::scalar>(*this);
  return binding ? binding->ops.kind : cap::scalar_kind::none;
}

bool type::is_scalar() const noexcept { return scalar() != cap::scalar_kind::none; }

const metadata_set& type::metadata() const noexcept {
  const auto* record = detail::type_access::registered_record_of(*this);
  return record ? record->metadata() : detail::empty_metadata_set();
}

property detail::project_member(type owner, const property_record* first, std::size_t i) noexcept {
  return property_access::make(first + i, owner);
}

property_range type::properties() const noexcept {
  const auto* record = detail::type_access::registered_record_of(*this);
  return record ? property_range{*this, record->properties()} : property_range{};
}

property type::find_property(caors::string_name property_name, member_search search) const {
  if (!property_name) {
    return {};
  }

  const auto* data = detail::type_access::registered_record_of(*this);
  if (!data)
    return {};
  if (const auto* field = data->find_property_ptr(property_name))
    return detail::property_access::make(field, *this);
  if (search == member_search::local_only || data->bases().empty())
    return {};

  if (registry_) {
    const auto* field = detail::member_index(*registry_).find_property(id(), property_name);
    return field ? detail::property_access::make(
                       field->member, detail::type_access::make(registry_, field->declaring), field)
                 : property{};
  }

  return {};
}

property type::find_property(std::string_view property_name, member_search search) const {
  const std::optional<caors::string_name> interned_name = caors::string_name::find(property_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_property(*interned_name, search);
}

overload_set detail::project_member(type owner, const overload_set_record* first,
                                    std::size_t i) noexcept {
  return method_access::make_set(first + i, owner);
}

method_range type::methods() const noexcept {
  const auto* record = detail::type_access::registered_record_of(*this);
  return record ? method_range{*this, record->methods()} : method_range{};
}

method type::find_method(caors::string_name method_name, member_search search) const {
  return find_overloads(method_name, search).overloads().at(0);
}

method type::find_method(std::string_view method_name, member_search search) const {
  return find_overloads(method_name, search).overloads().at(0);
}

overload_set type::find_overloads(caors::string_name method_name, member_search search) const {
  if (!method_name) {
    return {};
  }

  if (search == member_search::include_bases && registry_ && !bases().empty()) {
    const auto* entry = detail::member_index(*registry_).find_overloads(id(), method_name);
    return entry ? detail::method_access::make_set(
                       entry->member, detail::type_access::make(registry_, entry->declaring), entry)
                 : overload_set{};
  }
  const auto* data = detail::type_access::registered_record_of(*this);
  return data ? detail::method_access::make_set(data->find_overloads_ptr(method_name), *this)
              : overload_set{};
}

overload_set type::find_overloads(std::string_view method_name, member_search search) const {
  const std::optional<caors::string_name> interned_name = caors::string_name::find(method_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_overloads(*interned_name, search);
}

nested_type detail::project_member(type owner, const nested_type_record* first, std::size_t i) {
  const auto& entry = first[i];
  const auto* registry = type_access::registry_of(owner);
  return {entry.name, registry ? registry->find_type(entry.nested_type) : type{}};
}

nested_type_range type::nested_types() const noexcept {
  const auto* record = detail::type_access::registered_record_of(*this);
  return record ? nested_type_range{*this, record->nested_types()} : nested_type_range{};
}

type type::find_nested(caors::string_name nested_name) const {
  if (registry_ == nullptr || !nested_name) {
    return {};
  }

  const detail::type_record* data = detail::type_access::registered_record_of(*this);
  const detail::nested_type_record* nested_type =
      data != nullptr ? data->find_nested_type_ptr(nested_name) : nullptr;
  return nested_type != nullptr ? registry_->find_type(nested_type->nested_type) : type{};
}

type type::find_nested(std::string_view nested_name) const {
  const std::optional<caors::string_name> interned_name = caors::string_name::find(nested_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_nested(*interned_name);
}

namespace detail {

type make_type_view(const registry* context, type_id id, const type_descriptor* fallback) noexcept {
  if (context && id) {
    meta::type registered = context->find_type(id);
    if (registered) {
      return registered;
    }
  }

  if (!fallback) {
    return {};
  }

  return type_access::from_native(context, fallback);
}

} // namespace detail

} // namespace caors::meta

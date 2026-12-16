// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/type.h"
#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type/resolve_native_type.h"
#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/method.h"
#include "caors/meta/native_type_ops.h"
#include "caors/meta/property.h"
#include "caors/meta/registry.h"
#include "detail/method/access.h"
#include "detail/method/overloads_record.h"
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

type detail::project_member(type owner, const base_record* first, std::size_t i) {
  const auto* registry = type_access::registry_of(owner);
  return registry ? registry->find_type(first[i].base) : type{};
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

declared_members type::declared() const noexcept { return declared_members{*this}; }

property detail::project_member(type owner, const indexed_property& entry) noexcept {
  return property_access::make(
      entry.member, type_access::make(type_access::registry_of(owner), entry.declaring), &entry);
}

property_range declared_members::properties() const noexcept {
  const auto* record = detail::type_access::registered_record_of(owner_);
  return record ? property_range{owner_, record->properties()} : property_range{};
}

property_range type::properties() const noexcept {
  if (!registry_ || bases().empty())
    return declared().properties();
  const auto order = detail::member_index(*registry_).visible_properties(id());
  return {order.size(), {*this, nullptr, order.data()}};
}

property declared_members::find_property(string_name name) const {
  const auto* record = detail::type_access::registered_record_of(owner_);
  return record && name ? detail::property_access::make(record->find_property(name), owner_)
                        : property{};
}

property type::find_property(string_name name) const {
  if (!registry_ || bases().empty())
    return declared().find_property(name);
  const auto* entry = name ? detail::member_index(*registry_).find_property(id(), name) : nullptr;
  return entry ? detail::project_member(*this, *entry) : property{};
}

property type::find_property(std::string_view name) const {
  const auto interned = string_name::find(name);
  return interned ? find_property(*interned) : property{};
}

property declared_members::find_property(std::string_view name) const {
  const auto interned = string_name::find(name);
  return interned ? find_property(*interned) : property{};
}

overloads detail::project_member(type owner, const overloads_record* first,
                                 std::size_t i) noexcept {
  return method_access::make_overloads(first + i, owner);
}

overloads detail::project_member(type owner, const indexed_method& entry) noexcept {
  return method_access::make_overloads(
      entry.member, type_access::make(type_access::registry_of(owner), entry.declaring), &entry);
}

method_range declared_members::methods() const noexcept {
  const auto* record = detail::type_access::registered_record_of(owner_);
  return record ? method_range{owner_, record->overloads()} : method_range{};
}

method_range type::methods() const noexcept {
  if (!registry_ || bases().empty())
    return declared().methods();
  const auto order = detail::member_index(*registry_).visible_methods(id());
  return {order.size(), {*this, nullptr, order.data()}};
}

overloads declared_members::find_overloads(string_name name) const {
  const auto* record = detail::type_access::registered_record_of(owner_);
  return record && name
             ? detail::method_access::make_overloads(record->find_overloads(name), owner_)
             : overloads{};
}

overloads type::find_overloads(string_name name) const {
  if (!registry_ || bases().empty())
    return declared().find_overloads(name);
  const auto* entry = name ? detail::member_index(*registry_).find_overloads(id(), name) : nullptr;
  return entry ? detail::project_member(*this, *entry) : overloads{};
}

overloads type::find_overloads(std::string_view name) const {
  const auto interned = string_name::find(name);
  return interned ? find_overloads(*interned) : overloads{};
}

method type::find_method(string_name name) const { return find_overloads(name).at(0); }

method type::find_method(std::string_view name) const { return find_overloads(name).at(0); }

overloads declared_members::find_overloads(std::string_view name) const {
  const auto interned = string_name::find(name);
  return interned ? find_overloads(*interned) : overloads{};
}

method declared_members::find_method(string_name name) const { return find_overloads(name).at(0); }

method declared_members::find_method(std::string_view name) const {
  return find_overloads(name).at(0);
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
      data != nullptr ? data->find_nested_type(nested_name) : nullptr;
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

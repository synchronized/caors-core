// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/type.h"
#include "detail/method/access.h"
#include "detail/property/access.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type_data.h"
#include "caors/meta/detail/type/resolve_native_type.h"
#include "caors/meta/method.h"
#include "caors/meta/native_type_ops.h"
#include "caors/meta/property.h"
#include "caors/meta/registry.h"
#include "detail/registry_state.h"

namespace caors::meta {
namespace {
// 冻结前尚未建立继承索引，成员查找只沿唯一的直接基类逐级向上。
type single_base(type owner) {
  const auto bases = owner.bases();
  return bases.size() == 1 ? bases.front() : type{};
}
} // namespace

bool type::valid() const noexcept { return native_ != nullptr; }

const caors::storage_ops* type::storage_ops() const noexcept {
  return native_ ? native_->storage : nullptr;
}

const native_type_ops* type::native_ops() const noexcept {
  return native_ ? &native_->native : nullptr;
}

std::size_t type::size() const noexcept { return native_ ? native_->size : 0; }

std::size_t type::alignment() const noexcept { return native_ ? native_->alignment : 0; }

bool type::value_constructible() const noexcept {
  const auto* native = native_ops();
  return storage_ops() && native && native->value_construct;
}

type_id type::id() const noexcept {
  return native_ ? native_->id : data_ ? data_->id : type_id{};
}

identity::string_name type::name() const noexcept {
  return data_     ? data_->name
         : native_ ? native_->resolve_name({}).value_or(identity::string_name{})
                   : identity::string_name{};
}

identity::guid type::guid() const noexcept {
  return data_ ? data_->guid : native_ ? native_->guid : identity::guid{};
}

type detail::project_member(type owner, const parent_cast_ops* first, std::size_t i) {
  const auto* registry = type_access::registry_of(owner);
  return registry ? registry->find_type(first[i].parent) : type{};
}

base_range type::bases() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? base_range{*this, record->bases()} : base_range{};
}

cap::scalar_kind type::scalar() const noexcept {
  const auto* binding = cap::detail::selected_binding<cap::scalar>(*this);
  return binding ? binding->ops.kind : cap::scalar_kind::none;
}

bool type::is_scalar() const noexcept { return scalar() != cap::scalar_kind::none; }

const metadata_set& type::metadata() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? record->metadata() : detail::empty_metadata_set();
}

property detail::project_member(type owner, const property_data* first, std::size_t i) noexcept {
  return property_access::make(first + i, owner);
}

property_range type::properties() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? property_range{*this, record->properties()} : property_range{};
}

property type::find_property(identity::string_name property_name, member_search search) const {
  if (!property_name) {
    return {};
  }

  const detail::type_data* data = detail::type_access::registered_data_of(*this);
  if (data != nullptr) {
    property found = detail::property_access::make(data->find_property_ptr(property_name), *this);
    if (found || search == member_search::local_only) {
      return found;
    }
  }

  if (registry_ && registry_->frozen()) {
    const auto* field = detail::registry_access::state(*registry_)->find_property(id(), property_name);
    return field ? detail::property_access::make(
                       field->member, detail::type_access::make(registry_, field->declaring), field)
                 : property{};
  }

  for (type base = single_base(*this); base; base = single_base(base)) {
    const detail::type_data* base_data = detail::type_access::registered_data_of(base);
    if (base_data != nullptr) {
      property found =
          detail::property_access::make(base_data->find_property_ptr(property_name), base);
      if (found) {
        return found;
      }
    }
  }

  return {};
}

property type::find_property(std::string_view property_name, member_search search) const {
  const std::optional<identity::string_name> interned_name = identity::string_name::find(property_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_property(*interned_name, search);
}

overload_set detail::project_member(type owner, const overload_set_data* first,
                                  std::size_t i) noexcept {
  return method_access::make_set(first + i, owner);
}

method_range type::methods() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? method_range{*this, record->methods()} : method_range{};
}

overload_set type::find_method(identity::string_name method_name, member_search search) const {
  if (!method_name) {
    return {};
  }

  if (search == member_search::include_bases && registry_ && registry_->frozen() && !bases().empty()) {
    const auto* entry = detail::registry_access::state(*registry_)->find_method(id(), method_name);
    return entry ? detail::method_access::make_set(
                       entry->member, detail::type_access::make(registry_, entry->declaring), entry)
                 : overload_set{};
  }
  const detail::type_data* data = detail::type_access::registered_data_of(*this);
  if (data != nullptr) {
    overload_set found = detail::method_access::make_set(data->find_method_ptr(method_name), *this);
    if (found || search == member_search::local_only) {
      return found;
    }
  }

  for (type base = single_base(*this); base; base = single_base(base)) {
    const detail::type_data* base_data = detail::type_access::registered_data_of(base);
    if (base_data != nullptr) {
      overload_set found =
          detail::method_access::make_set(base_data->find_method_ptr(method_name), base);
      if (found) {
        return found;
      }
    }
  }

  return {};
}

overload_set type::find_method(std::string_view method_name, member_search search) const {
  const std::optional<identity::string_name> interned_name = identity::string_name::find(method_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_method(*interned_name, search);
}

nested_type detail::project_member(type owner, const nested_type_data* first, std::size_t i) {
  const auto& entry = first[i];
  const auto* registry = type_access::registry_of(owner);
  return {entry.name, registry ? registry->find_type(entry.nested_type) : type{}};
}

nested_type_range type::nested_types() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? nested_type_range{*this, record->nested_types()} : nested_type_range{};
}

type type::find_nested(identity::string_name nested_name) const {
  if (registry_ == nullptr || !nested_name) {
    return {};
  }

  const detail::type_data* data = detail::type_access::registered_data_of(*this);
  const detail::nested_type_data* nested_type =
      data != nullptr ? data->find_nested_type_ptr(nested_name) : nullptr;
  return nested_type != nullptr ? registry_->find_type(nested_type->nested_type) : type{};
}

type type::find_nested(std::string_view nested_name) const {
  const std::optional<identity::string_name> interned_name = identity::string_name::find(nested_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_nested(*interned_name);
}

namespace detail {

type make_type_view(const registry* context, type_id id,
                    const type_descriptor* fallback) noexcept {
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

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/type.h"
#include "detail/registry_state.h"
#include "caors/meta/annotated_construction.h"
#include "caors/meta/detail/method_access.h"
#include "caors/meta/detail/property_access.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/detail/type_record.h"
#include "caors/meta/detail/type_view.h"
#include "caors/meta/method.h"
#include "caors/meta/property.h"
#include "caors/meta/registry.h"

#include "detail/registry_state.h"

namespace caors::meta {
bool type::valid() const noexcept { return native_ != nullptr; }

const core::storage_ops* type::storage_ops() const noexcept {
  return native_ ? native_->storage : nullptr;
}

const native_type_ops* type::native_ops() const noexcept {
  return native_ ? &native_->native : nullptr;
}

type_id type::id() const noexcept {
  return native_ ? native_->id : data_ ? data_->id() : type_id{};
}

base::string_name type::name() const noexcept {
  return data_ ? data_->name() : native_ ? native_->name : base::string_name{};
}

base::guid type::guid() const noexcept {
  return data_ ? data_->guid() : native_ ? native_->guid : base::guid{};
}

type_id type::parent_id() const noexcept {
  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  return data != nullptr ? data->parent_id() : type_id::invalid();
}

type type::parent() const noexcept {
  if (registry_ == nullptr || !parent_id()) {
    return {};
  }

  return registry_->find_type(parent_id());
}

cap::scalar_kind type::scalar() const noexcept {
  const auto* binding = cap::detail::selected_binding<cap::scalar>(*this);
  return binding ? binding->ops.kind : cap::scalar_kind::none;
}

bool type::is_scalar() const noexcept { return scalar() != cap::scalar_kind::none; }

wrapper_semantics type::wrapper() const noexcept {
  return native_ ? native_->wrapper : wrapper_semantics::none;
}

bool type::indirect() const noexcept { return native_ && native_->wrapped_type; }

bool type::nullable() const noexcept { return native_ && native_->nullable; }

type type::wrapped_type() const noexcept {
  if (!indirect())
    return {};
  return detail::make_type_view(registry_, native_->wrapped_id, native_->wrapped_type());
}

std::span<const native_construction> type::constructions() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? record->constructions() : std::span<const native_construction>{};
}

const metadata_set& type::metadata() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? record->metadata() : detail::empty_metadata_set();
}

property detail::project_member(type owner, const property_record* first, std::size_t i) noexcept {
  return property_access::make(first + i, owner);
}

property_range type::properties() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? property_range{*this, record->properties()} : property_range{};
}

property type::find_property(base::string_name property_name, member_search search) const {
  if (!property_name) {
    return {};
  }

  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  if (data != nullptr) {
    property found = detail::property_access::make(data->find_property_ptr(property_name), *this);
    if (found || search == member_search::local_only) {
      return found;
    }
  }

  if (registry_ && registry_->frozen()) {
    const auto* field = detail::registry_access::state(*registry_)->find_property(id(), property_name);
    return field ? detail::property_access::make(field->member, detail::type_access::make(registry_, field->declaring))
                 : property{};
  }

  type base = parent();
  while (base) {
    const detail::type_record* base_data = detail::type_access::registered_data_of(base);
    if (base_data != nullptr) {
      property found =
          detail::property_access::make(base_data->find_property_ptr(property_name), base);
      if (found) {
        return found;
      }
    }

    base = base.parent();
  }

  return {};
}

property type::find_property(std::string_view property_name, member_search search) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(property_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_property(*interned_name, search);
}

method_set detail::project_member(type owner, const method_set_record* first,
                                  std::size_t i) noexcept {
  return method_access::make_set(first + i, owner);
}

method_range type::methods() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? method_range{*this, record->methods()} : method_range{};
}

method_set type::find_method(base::string_name method_name, member_search search) const {
  if (!method_name) {
    return {};
  }

  if (search == member_search::include_bases && parent_id() && registry_ && registry_->frozen()) {
    const auto* entry = detail::registry_access::state(*registry_)->find_method(id(), method_name);
    return entry ? detail::method_access::make_set(
                       entry->member, detail::type_access::make(registry_, entry->declaring), entry)
                 : method_set{};
  }
  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  if (data != nullptr) {
    method_set found = detail::method_access::make_set(data->find_method_ptr(method_name), *this);
    if (found || search == member_search::local_only) {
      return found;
    }
  }

  type base = parent();
  while (base) {
    const detail::type_record* base_data = detail::type_access::registered_data_of(base);
    if (base_data != nullptr) {
      method_set found =
          detail::method_access::make_set(base_data->find_method_ptr(method_name), base);
      if (found) {
        return found;
      }
    }

    base = base.parent();
  }

  return {};
}

method_set type::find_method(std::string_view method_name, member_search search) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(method_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_method(*interned_name, search);
}

std::size_t type::nested_count() const noexcept {
  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  return data != nullptr ? data->nested_type_count() : 0;
}

base::string_name type::nested_name_at(std::size_t index) const noexcept {
  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  const detail::nested_type_data* nested_type =
      data != nullptr ? data->nested_type_at(index) : nullptr;
  return nested_type != nullptr ? nested_type->name : base::string_name{};
}

type type::nested_at(std::size_t index) const {
  if (registry_ == nullptr) {
    return {};
  }

  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  const detail::nested_type_data* nested_type =
      data != nullptr ? data->nested_type_at(index) : nullptr;
  return nested_type != nullptr ? registry_->find_type(nested_type->nested_type) : type{};
}

type type::find_nested(base::string_name nested_name) const {
  if (registry_ == nullptr || !nested_name) {
    return {};
  }

  const detail::type_record* data = detail::type_access::registered_data_of(*this);
  const detail::nested_type_data* nested_type =
      data != nullptr ? data->find_nested_type_ptr(nested_name) : nullptr;
  return nested_type != nullptr ? registry_->find_type(nested_type->nested_type) : type{};
}

type type::find_nested(std::string_view nested_name) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(nested_name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_nested(*interned_name);
}

namespace detail {

type make_type_view(const registry* context, type_id id,
                    const native_type_descriptor* fallback) noexcept {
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

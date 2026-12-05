// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/module.h"
#include "caors/meta/error.h"

#include "caors/meta/detail/method_access.h"
#include "caors/meta/detail/module_access.h"
#include "caors/meta/detail/property/access.h"

#include "caors/meta/detail/type_access.h"
#include "caors/meta/registry_builder.h"
#include "detail/registry_state.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace detail {

bool module_data::valid() const noexcept {
  if (!name_) {
    return false;
  }

  for (const property_data& property : properties_) {
    if (!property.valid()) {
      return false;
    }
  }

  for (const overload_set_data& method : methods_) {
    if (!method.valid()) {
      return false;
    }
  }

  return true;
}

std::span<const property_data> module_data::properties() const noexcept { return properties_; }

const property_data* module_data::find_property_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  for (const property_data& property : properties_) {
    if (property.name == name) {
      return &property;
    }
  }

  return nullptr;
}

error module_data::add_property(property_data property) {
  if (!property.valid()) {
    return {registration_errc::invalid_argument};
  }

  if (find_property_ptr(property.name) != nullptr) {
    return {registration_errc::duplicate_field};
  }

  properties_.push_back(std::move(property));
  return {};
}

std::span<const overload_set_data> module_data::methods() const noexcept { return methods_; }

overload_set_data* module_data::mutable_find_method_ptr(base::string_name name) noexcept {
  if (!name) {
    return nullptr;
  }

  for (overload_set_data& method : methods_) {
    if (method.name() == name) {
      return &method;
    }
  }

  return nullptr;
}

const overload_set_data* module_data::find_method_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  for (const overload_set_data& method : methods_) {
    if (method.name() == name) {
      return &method;
    }
  }

  return nullptr;
}

std::optional<std::size_t> module_data::add_method(method_data method) {
  if (!method.valid() || !method.name) {
    return std::nullopt;
  }

  overload_set_data* existing = mutable_find_method_ptr(method.name);
  if (existing != nullptr) {
    return existing->add_overload(std::move(method));
  }

  overload_set_data overload_set{method.name, methods_.get_allocator().resource()};
  std::optional<std::size_t> overload_index = overload_set.add_overload(std::move(method));
  if (!overload_index.has_value()) {
    return std::nullopt;
  }

  methods_.push_back(std::move(overload_set));
  return overload_index;
}

} // namespace detail

module::module(const registry* registry, const detail::module_data* data) noexcept
    : scope_(detail::type_access::make(registry, nullptr)), data_(data) {}

bool module::valid() const noexcept { return data_ != nullptr && data_->valid(); }

base::string_name module::name() const noexcept {
  const detail::module_data* record = detail::module_access::data_of(*this);
  return record != nullptr ? record->name() : base::string_name{};
}

property_range module::properties() const noexcept {
  const auto* record = detail::module_access::data_of(*this);
  return record ? property_range{scope_, record->properties()} : property_range{};
}

property module::find_property(base::string_name name) const {
  const detail::module_data* record = detail::module_access::data_of(*this);
  return record != nullptr ? detail::property_access::make(record->find_property_ptr(name), scope_)
                           : property{};
}

property module::find_property(std::string_view name) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(name);
  return interned_name.has_value() ? find_property(*interned_name) : property{};
}

method_range module::methods() const noexcept {
  const auto* record = detail::module_access::data_of(*this);
  return record ? method_range{scope_, record->methods()} : method_range{};
}

overload_set module::find_method(base::string_name name) const {
  const detail::module_data* record = detail::module_access::data_of(*this);
  return record != nullptr ? detail::method_access::make_set(record->find_method_ptr(name), scope_)
                           : overload_set{};
}

overload_set module::find_method(std::string_view name) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(name);
  return interned_name.has_value() ? find_method(*interned_name) : overload_set{};
}

module_builder::module_builder(const std::shared_ptr<registry>& target, string_name name)
    : registry_(target) {
  if (!name || !target) {
    status_ = registration_errc::invalid_argument;
    return;
  }
  auto& state = *detail::registry_access::state(*target);
  module_ = &state.modules.try_emplace(name, name, state.resource).first->second;
}

std::shared_ptr<registry> module_builder::writable_registry() {
  if (status_)
    return {};
  auto target = registry_.lock();
  if (!target || target->frozen()) {
    status_ = registration_errc::frozen;
    return {};
  }
  return target;
}

error module_builder::add_property(detail::property_data property) {
  return module_->add_property(std::move(property));
}

error module_builder::add_method(detail::method_data method) {
  return module_->add_method(std::move(method)) ? error{}
                                                : error{registration_errc::duplicate_method};
}

module_builder registry_builder::module(std::string_view name) {
  return module_builder{registry_, string_name::intern(name)};
}

meta::module registry_ref::find_module(std::string_view name) const {
  const auto key = string_name::find(name);
  return key ? find_module(*key) : module{};
}

meta::module registry_ref::find_module(string_name name) const {
  if (!registry_ || !name)
    return {};
  const auto& modules = detail::registry_access::state(*registry_)->modules;
  const auto found = modules.find(name);
  return found == modules.end() ? module{}
                                : detail::module_access::make(registry_.get(), &found->second);
}

} // namespace caors::meta

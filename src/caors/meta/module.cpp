// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/module.h"
#include "caors/meta/error.h"

#include "caors/meta/detail/method_access.h"
#include "caors/meta/detail/module_access.h"
#include "caors/meta/detail/property_access.h"

#include "caors/meta/detail/type_access.h"
#include "caors/meta/registry_builder.h"
#include "detail/registry_state.h"

#include <optional>
#include <utility>

namespace caors::meta {
namespace detail {

bool module_record::valid() const noexcept {
  if (!name_) {
    return false;
  }

  for (const property_record& property : properties_) {
    if (!property.valid()) {
      return false;
    }
  }

  for (const method_set_record& method : methods_) {
    if (!method.valid()) {
      return false;
    }
  }

  return true;
}

std::size_t module_record::property_count() const noexcept { return properties_.size(); }

const property_record* module_record::property_at(std::size_t index) const noexcept {
  return index < properties_.size() ? &properties_[index] : nullptr;
}

const property_record* module_record::find_property_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  for (const property_record& property : properties_) {
    if (property.name() == name) {
      return &property;
    }
  }

  return nullptr;
}

error module_record::add_property(property_record property) {
  if (!property.valid()) {
    return {registration_errc::invalid_argument};
  }

  if (find_property_ptr(property.name()) != nullptr) {
    return {registration_errc::duplicate_field};
  }

  properties_.push_back(std::move(property));
  return {};
}

std::size_t module_record::method_count() const noexcept { return methods_.size(); }

const method_set_record* module_record::method_at(std::size_t index) const noexcept {
  return index < methods_.size() ? &methods_[index] : nullptr;
}

method_set_record* module_record::mutable_find_method_ptr(base::string_name name) noexcept {
  if (!name) {
    return nullptr;
  }

  for (method_set_record& method : methods_) {
    if (method.name() == name) {
      return &method;
    }
  }

  return nullptr;
}

const method_set_record* module_record::find_method_ptr(base::string_name name) const noexcept {
  if (!name) {
    return nullptr;
  }

  for (const method_set_record& method : methods_) {
    if (method.name() == name) {
      return &method;
    }
  }

  return nullptr;
}

std::optional<std::size_t> module_record::add_method(method_record method) {
  if (!method.valid() || !method.name()) {
    return std::nullopt;
  }

  method_set_record* existing = mutable_find_method_ptr(method.name());
  if (existing != nullptr) {
    return existing->add_overload(std::move(method));
  }

  method_set_record method_set{method.name(), methods_.get_allocator().resource()};
  std::optional<std::size_t> overload_index = method_set.add_overload(std::move(method));
  if (!overload_index.has_value()) {
    return std::nullopt;
  }

  methods_.push_back(std::move(method_set));
  return overload_index;
}

} // namespace detail

module_view::module_view(const registry* registry, const detail::module_record* data) noexcept
    : scope_(detail::type_access::make(registry, nullptr)), data_(data) {}

bool module_view::valid() const noexcept { return data_ != nullptr && data_->valid(); }

base::string_name module_view::name() const noexcept {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? module->name() : base::string_name{};
}

std::size_t module_view::property_count() const noexcept {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? module->property_count() : 0;
}

property module_view::property_at(std::size_t index) const {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? detail::property_access::make(module->property_at(index), scope_)
                           : property{};
}

property module_view::find_property(base::string_name name) const {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? detail::property_access::make(module->find_property_ptr(name), scope_)
                           : property{};
}

property module_view::find_property(std::string_view name) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(name);
  return interned_name.has_value() ? find_property(*interned_name) : property{};
}

std::size_t module_view::method_count() const noexcept {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? module->method_count() : 0;
}

method_set module_view::method_at(std::size_t index) const {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? detail::method_access::make_set(module->method_at(index), scope_)
                           : method_set{};
}

method_set module_view::find_method(base::string_name name) const {
  const detail::module_record* module = detail::module_access::data_of(*this);
  return module != nullptr ? detail::method_access::make_set(module->find_method_ptr(name), scope_)
                           : method_set{};
}

method_set module_view::find_method(std::string_view name) const {
  const std::optional<base::string_name> interned_name = base::string_name::find(name);
  return interned_name.has_value() ? find_method(*interned_name) : method_set{};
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

error module_builder::add_property(detail::property_record property) {
  return module_->add_property(std::move(property));
}

error module_builder::add_method(detail::method_record method) {
  return module_->add_method(std::move(method)) ? error{}
                                                : error{registration_errc::duplicate_method};
}

module_builder registry_builder::module(std::string_view name) {
  return module_builder{registry_, string_name::intern(name)};
}

module_view registry_ref::find_module(std::string_view name) const {
  const auto key = string_name::find(name);
  return key ? find_module(*key) : module_view{};
}

module_view registry_ref::find_module(string_name name) const {
  if (!registry_ || !name)
    return {};
  const auto& modules = detail::registry_access::state(*registry_)->modules;
  const auto found = modules.find(name);
  return found == modules.end() ? module_view{}
                                : detail::module_access::make(registry_.get(), &found->second);
}

} // namespace caors::meta

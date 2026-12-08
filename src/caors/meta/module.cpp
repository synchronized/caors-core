// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/module.h"

#include "caors/meta/detail/type/access.h"
#include "detail/method/access.h"
#include "detail/module/data.h"
#include "detail/property/access.h"

namespace caors::meta {

module::module(const registry* registry, const detail::module_data* data) noexcept
    : scope_(detail::type_access::make(registry, nullptr)), data_(data) {}

bool module::valid() const noexcept { return data_ != nullptr; }

identity::string_name module::name() const noexcept {
  return data_ ? data_->name() : identity::string_name{};
}

property_range module::properties() const noexcept {
  return data_ ? property_range{scope_, data_->properties()} : property_range{};
}

property module::find_property(identity::string_name name) const {
  return data_ ? detail::property_access::make(data_->find_property(name), scope_) : property{};
}

property module::find_property(std::string_view name) const {
  const std::optional<identity::string_name> interned_name = identity::string_name::find(name);
  return interned_name.has_value() ? find_property(*interned_name) : property{};
}

method_range module::methods() const noexcept {
  return data_ ? method_range{scope_, data_->methods()} : method_range{};
}

overload_set module::find_method(identity::string_name name) const {
  return data_ ? detail::method_access::make_set(data_->find_method(name), scope_) : overload_set{};
}

overload_set module::find_method(std::string_view name) const {
  const std::optional<identity::string_name> interned_name = identity::string_name::find(name);
  return interned_name.has_value() ? find_method(*interned_name) : overload_set{};
}

} // namespace caors::meta

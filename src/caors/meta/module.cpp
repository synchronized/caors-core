// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/module.h"

#include "caors/meta/detail/type/access.h"
#include "detail/method/access.h"
#include "detail/module/module_record.h"
#include "detail/property/access.h"

namespace caors::meta {

module::module(const registry* registry, const detail::module_record* data) noexcept
    : scope_(detail::type_access::make(registry, nullptr)), data_(data) {}

bool module::valid() const noexcept { return data_ != nullptr; }

caors::string_name module::name() const noexcept {
  return data_ ? data_->name() : caors::string_name{};
}

property_range module::properties() const noexcept {
  return data_ ? property_range{scope_, data_->properties()} : property_range{};
}

property module::find_property(caors::string_name name) const {
  return data_ ? detail::property_access::make(data_->find_property(name), scope_) : property{};
}

property module::find_property(std::string_view name) const {
  const std::optional<caors::string_name> interned_name = caors::string_name::find(name);
  return interned_name.has_value() ? find_property(*interned_name) : property{};
}

method_range module::methods() const noexcept {
  return data_ ? method_range{scope_, data_->overloads()} : method_range{};
}

method module::find_method(caors::string_name name) const {
  return find_overloads(name).overloads().at(0);
}

method module::find_method(std::string_view name) const {
  return find_overloads(name).overloads().at(0);
}

overload_set module::find_overloads(caors::string_name name) const {
  return data_ ? detail::method_access::make_set(data_->find_overloads(name), scope_) : overload_set{};
}

overload_set module::find_overloads(std::string_view name) const {
  const std::optional<caors::string_name> interned_name = caors::string_name::find(name);
  return interned_name.has_value() ? find_overloads(*interned_name) : overload_set{};
}

} // namespace caors::meta

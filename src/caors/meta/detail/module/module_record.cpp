// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "module_record.h"

#include "caors/meta/error.h"

#include <algorithm>
#include <utility>

namespace caors::meta::detail {

const property_record* module_record::find_property(string_name name) const noexcept {
  const auto it = std::ranges::find(properties_, name, &property_record::name);
  return it == properties_.end() ? nullptr : &*it;
}

const overload_set_record* module_record::find_overloads(string_name name) const noexcept {
  const auto it = std::ranges::find(methods(), name, &overload_set_record::name);
  return it == methods().end() ? nullptr : &*it;
}

error module_record::add_property(property_record property) {
  if (!property.valid())
    return registration_errc::invalid_argument;
  if (find_property(property.name))
    return registration_errc::duplicate_field;

  properties_.push_back(std::move(property));
  return {};
}

error module_record::add_method(method_record method) {
  if (!method.valid())
    return registration_errc::invalid_argument;
  auto position = methods_.add(std::move(method));
  return position ? error{} : position.error();
}

} // namespace caors::meta::detail

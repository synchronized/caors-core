// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "data.h"

#include "caors/meta/error.h"

#include <algorithm>
#include <utility>

namespace caors::meta::detail {

const property_data* module_data::find_property(string_name name) const noexcept {
  const auto it = std::ranges::find(properties_, name, &property_data::name);
  return it == properties_.end() ? nullptr : &*it;
}

const overload_set_data* module_data::find_method(string_name name) const noexcept {
  const auto it = std::ranges::find(methods_, name, &overload_set_data::name);
  return it == methods_.end() ? nullptr : &*it;
}

error module_data::add_property(property_data property) {
  if (!property.valid())
    return registration_errc::invalid_argument;
  if (find_property(property.name))
    return registration_errc::duplicate_field;

  properties_.push_back(std::move(property));
  return {};
}

error module_data::add_method(method_data method) {
  if (!method.valid())
    return registration_errc::invalid_argument;
  const auto it = std::ranges::find(methods_, method.name, &overload_set_data::name);
  if (it != methods_.end())
    return it->add_overload(std::move(method)) ? error{}
                                               : error{registration_errc::duplicate_method};

  overload_set_data group{method.name, methods_.get_allocator().resource()};
  if (!group.add_overload(std::move(method)))
    return registration_errc::duplicate_method;
  methods_.push_back(std::move(group));
  return {};
}

} // namespace caors::meta::detail

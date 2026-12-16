// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/method/model.h"
#include "caors/meta/detail/module/global_property.h"
#include "caors/identity/string_name.h"
#include "caors/meta/registry.h"

namespace caors::meta {

template <typename Property>
module_builder& module_builder::property(std::string_view name, Property* value) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  if (!value) {
    status_ = registration_errc::invalid_argument;
    return *this;
  }
  const auto stored = string_name::try_intern(name, status_);
  if (status_.failed())
    return *this;
  status_ =
      add_property(detail::make_global_property_record(stored, value, target->internal_resource()));
  return *this;
}

template <typename Return, typename... Parameters>
module_builder& module_builder::function(std::string_view name, Return (*function)(Parameters...)) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  if (!function) {
    status_ = registration_errc::invalid_argument;
    return *this;
  }
  const auto stored = string_name::try_intern(name, status_);
  if (status_.failed())
    return *this;
  status_ =
      add_method(detail::make_global_method_record(stored, function, target->internal_resource()));
  return *this;
}

template <typename Callable>
  requires(!std::is_pointer_v<std::decay_t<Callable>> &&
           requires { typename detail::callable_signature_t<std::decay_t<Callable>>; })
module_builder& module_builder::function(std::string_view name, Callable&& callable) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  const auto stored = string_name::try_intern(name, status_);
  if (status_.failed())
    return *this;
  status_ = add_method(detail::make_global_callable_method_record(
      stored, std::forward<Callable>(callable), target->internal_resource()));
  return *this;
}

} // namespace caors::meta

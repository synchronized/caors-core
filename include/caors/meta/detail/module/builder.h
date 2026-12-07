// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/method/model.h"
#include "caors/meta/detail/module/global_property.h"
#include "caors/meta/detail/registration_name.h"
#include "caors/meta/registry.h"

namespace caors::meta {

template <typename Property>
module_builder& module_builder::property(std::string_view name, Property* value) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  const auto stored = detail::registration_name(name, status_);
  if (status_)
    return *this;
  status_ =
      add_property(detail::make_global_property_data(stored, value, target->internal_resource()));
  return *this;
}

template <typename Return, typename... Arguments>
module_builder& module_builder::function(std::string_view name, Return (*function)(Arguments...)) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  const auto stored = detail::registration_name(name, status_);
  if (status_)
    return *this;
  status_ =
      add_method(detail::make_global_method_data(stored, function, target->internal_resource()));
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

  const auto stored = detail::registration_name(name, status_);
  if (status_)
    return *this;
  status_ = add_method(detail::make_global_callable_method_data(
      stored, std::forward<Callable>(callable), target->internal_resource()));
  return *this;
}

} // namespace caors::meta

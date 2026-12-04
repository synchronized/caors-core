// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_MODULE_TEMPLATES_H_
#define CAORS_META_DETAIL_MODULE_TEMPLATES_H_

#include "caors/meta/detail/method_model.h"
#include "caors/meta/detail/module_record.h"
#include "caors/meta/detail/property_model.h"
#include "caors/meta/error.h"
#include "caors/meta/registry.h"

namespace caors::meta {

template <typename Property>
module_builder& module_builder::property(std::string_view name, Property* value) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  detail::property_record property =
      detail::make_global_property_record(name, value, target->internal_resource());
  if (!property.valid()) {
    status_ = {registration_errc::invalid_argument};
    return *this;
  }

  status_ = add_property(std::move(property));
  return *this;
}

template <typename Return, typename... Arguments>
module_builder& module_builder::function(std::string_view name, Return (*function)(Arguments...)) {
  const auto target = writable_registry();
  if (!target) {
    return *this;
  }

  detail::method_record method =
      detail::make_global_method_record(name, function, target->internal_resource());
  if (!method.valid()) {
    status_ = {registration_errc::invalid_argument};
    return *this;
  }

  status_ = add_method(std::move(method));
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

  detail::method_record method = detail::make_global_callable_method_record(
      name, std::forward<Callable>(callable), target->internal_resource());
  if (!method.valid()) {
    status_ = {registration_errc::invalid_argument};
    return *this;
  }

  status_ = add_method(std::move(method));
  return *this;
}

} // namespace caors::meta

#endif

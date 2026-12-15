// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/module.h"
#include "caors/meta/registry_builder.h"
#include "detail/registry/registry_state.h"

namespace caors::meta {

module_builder::module_builder(const std::shared_ptr<registry>& target, std::string_view text)
    : registry_(target) {
  auto name = string_name::try_intern(text, status_);
  if (status_.failed())
    return;
  if (!name || !target) {
    status_ = registration_errc::invalid_argument;
    return;
  }
  auto& state = *detail::registry_access::state(*target);
  module_ = &state.modules.try_emplace(name, name, state.resource).first->second;
}

std::shared_ptr<registry> module_builder::writable_registry() {
  if (status_.failed())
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
  return module_->add_method(std::move(method));
}

module_builder registry_builder::module(std::string_view name) {
  return module_builder{registry_, name};
}

} // namespace caors::meta

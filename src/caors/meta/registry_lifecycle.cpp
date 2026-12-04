// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "caors/meta/registry.h"
#include "caors/runtime.h"
#include "detail/registry_state.h"

namespace caors::meta {

registry::registry() : registry(registry_options{}) {}

registry::registry(registry_options options)
    : state_resource_(options.internal_resource != nullptr ? options.internal_resource
                                                           : &memory::process_resource()),
      options_(options),
      state_(memory::make<detail::registry_state>(state_resource_, state_resource_)) {}

registry::~registry() { memory::destroy(state_, state_resource_); }

registry& registry::instance() noexcept { return runtime::instance().get_meta_registry(); }

registry_management_policy registry::management_policy() const noexcept {
  return options_.management;
}

memory::memory_resource* registry::internal_resource() const noexcept { return state_resource_; }

bool registry::frozen() const noexcept { return state_->frozen.load(std::memory_order_acquire); }

error registry::add_registration(registration_fn fn) {
  if (fn == nullptr) {
    return {registration_errc::invalid_argument};
  }

  bool run_now = false;
  {
    std::lock_guard lock(state_->mutex);
    if (state_->frozen) {
      return {registration_errc::frozen};
    }
    for (const registration_fn existing : state_->registrations) {
      if (existing == fn) {
        return {registration_errc::already_exists};
      }
    }

    state_->registrations.push_back(fn);
    run_now = state_->registrations_ran;
  }

  return run_now ? fn() : error{};
}

error registry::run_registrations() {
  core::vector<registration_fn> registrations;
  {
    std::lock_guard lock(state_->mutex);
    if (state_->frozen) {
      return {registration_errc::frozen};
    }
    if (state_->registrations_ran) {
      return {};
    }

    state_->registrations_ran = true;
    registrations = state_->registrations;
  }

  for (const registration_fn fn : registrations) {
    if (fn == nullptr) {
      return {registration_errc::invalid_argument};
    }

    const error status = fn();
    if (status) {
      return status;
    }
  }

  return {};
}

error registry::init() {
  const error registration_status = run_registrations();
  if (registration_status) {
    return registration_status;
  }

  const error validation_status = validate();
  if (validation_status) {
    return validation_status;
  }

  if (options_.management == registry_management_policy::frozen_read_optimized) {
    return freeze();
  }

  return {};
}

error registry::freeze() {
  {
    std::lock_guard lock{state_->mutex};
    if (state_->frozen) {
      return {};
    }
  }

  const error registration_status = run_registrations();
  if (registration_status) {
    return registration_status;
  }

  std::lock_guard lock{state_->mutex};
  if (auto status = detail::validate_registry(*state_))
    return status;
  state_->freeze();
  return {};
}

error registry::validate() const {
  std::lock_guard lock{state_->mutex};
  return detail::validate_registry(*state_);
}

registry& get_registry() noexcept { return registry::instance(); }

namespace detail {

error register_registration(registration_fn fn) { return get_registry().add_registration(fn); }

} // namespace detail

error run_registrations() { return get_registry().run_registrations(); }

error init_registry() { return get_registry().init(); }

error freeze_registry() { return get_registry().freeze(); }

error validate_registry() { return get_registry().validate(); }

} // namespace caors::meta

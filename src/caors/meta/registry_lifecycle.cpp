// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"
#include "caors/meta/error.h"
#include "caors/meta/registry.h"
#include "detail/registry_state.h"

namespace caors::meta {

registry::registry() : registry(registry_options{}) {}

registry::registry(registry_options options)
    : state_resource_(options.internal_resource != nullptr ? options.internal_resource
                                                           : &memory::default_resource()),
      state_(memory::make<detail::registry_state>(state_resource_, state_resource_)) {}

registry::~registry() { memory::destroy(state_, state_resource_); }

memory::memory_resource* registry::internal_resource() const noexcept { return state_resource_; }

bool registry::frozen() const noexcept { return state_->frozen.load(std::memory_order_acquire); }

error registry::freeze() {
  std::lock_guard lock{state_->mutex};
  if (state_->frozen)
    return {};
  if (auto status = detail::validate_registry(*state_); status.cause.failed())
    return status.cause;
  return state_->freeze().cause;
}

error registry::validate() const {
  std::lock_guard lock{state_->mutex};
  return detail::validate_registry(*state_).cause;
}

} // namespace caors::meta

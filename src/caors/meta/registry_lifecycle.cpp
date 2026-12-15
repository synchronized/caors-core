// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/memory/resource.h"
#include "caors/meta/error.h"
#include "caors/meta/registry.h"
#include "detail/registry/registry_state.h"

namespace caors::meta {

registry::registry(construction_key, registry_options options)
    : state_resource_(options.internal_resource != nullptr ? options.internal_resource
                                                           : &caors::default_resource()),
      state_(caors::make<detail::registry_state>(state_resource_, state_resource_)) {}

registry::~registry() { caors::destroy(state_, state_resource_); }

caors::memory_resource* registry::internal_resource() const noexcept { return state_resource_; }

bool registry::frozen() const noexcept { return state_->frozen.load(std::memory_order_acquire); }

} // namespace caors::meta

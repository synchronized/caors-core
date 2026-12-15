// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "detail/registry/registry_state.h"

namespace caors::meta {

result<registry_ref, build_diagnostic> registry_builder::build() {
  if (!registry_)
    return unexpected{build_diagnostic{registration_errc::invalid_argument}};

  auto& state = *detail::registry_access::state(*registry_);
  if (auto diagnostic = detail::publish_registry(state, extensions_.get());
      diagnostic.cause.failed())
    return unexpected{diagnostic};
  extensions_.reset();
  return registry_ref{std::move(registry_)};
}
} // namespace caors::meta

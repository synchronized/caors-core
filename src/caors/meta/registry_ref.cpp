// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/type_access.h"

namespace caors::meta {
bool registry_ref::owns(const meta::type& type) const noexcept {
  return registry_ && type && detail::type_access::registry_of(type) == registry_.get();
}
} // namespace caors::meta

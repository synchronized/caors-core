// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/error.h"
#include "detail/registry/registry_state.h"

#include "caors/meta/detail/type/type_record.h"
#include "caors/meta/registry.h"

namespace caors::meta {

error registry::validate_type(const detail::type_record& candidate) const {
  return state_->types.check_insert(candidate);
}

error registry::stage_type(detail::type_record_ptr& candidate) {
  if (frozen())
    return registration_errc::frozen;
  return state_->types.insert(candidate);
}

} // namespace caors::meta

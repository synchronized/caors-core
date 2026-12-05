// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/pending_type.h"
#include "caors/meta/error.h"

namespace caors::meta::detail {

error pending_type::validate() const noexcept {
  if (!data_.valid() || !data_.id || !data_.name || !data_.descriptor ||
      !data_.members_valid()) {
    return {registration_errc::invalid_type};
  }

  for (const auto& base : data_.bases()) {
    if (!base.parent || ((base.const_upcast == nullptr) != (base.mutable_upcast == nullptr)))
      return registration_errc::invalid_type;
  }

  return {};
}

} // namespace caors::meta::detail

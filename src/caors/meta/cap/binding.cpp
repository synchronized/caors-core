// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/binding.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap::detail {
const void* find_contract_binding(const meta::type& owner, cap::capability_id id) noexcept {
  const auto* record = meta::detail::type_access::data_of(owner);
  if (!record || !id)
    return nullptr;
  if (const auto* binding = record->find_capability(id))
    return binding;
  return record->find_static_capability(id);
}

} // namespace caors::meta::cap::detail

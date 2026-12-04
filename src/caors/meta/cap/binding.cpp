// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/binding.h"
#include "caors/meta/detail/type_access.h"

namespace caors::meta::cap::detail {
const void* find_contract_binding(const meta::type& owner, cap::capability_id id) noexcept {
  if (!id)
    return nullptr;
  if (const auto* record = meta::detail::type_access::registered_data_of(owner))
    if (const auto* binding = record->find_capability(id))
      return binding;
  const auto* native = meta::detail::type_access::native_of(owner);
  return native ? native->find_capability(id) : nullptr;
}

} // namespace caors::meta::cap::detail

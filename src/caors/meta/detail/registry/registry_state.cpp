// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry_state.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/error.h"
#include <algorithm>
#include <unordered_map>

#include "caors/meta/detail/type/access.h"

#include <utility>

namespace caors::meta::detail {
build_diagnostic registry_state::freeze() {
  if (frozen.load(std::memory_order_relaxed))
    return {};
  if (auto status = index.build(types, resource); status.cause.failed())
    return status;
  frozen.store(true, std::memory_order_release);
  return {};
}

namespace {

build_diagnostic validate_representations(const registry_state& state) {
  const auto contract = cap::contract_id<cap::representation>();
  std::unordered_map<const type_data*, bool> complete;
  std::vector<const type_data*> path;
  for (const auto& entry : state.types) {
    const type_data* record = entry.second.get();
    while (record) {
      auto* raw = record->find_capability(contract);
      if (!raw && record->descriptor)
        raw = record->descriptor->find_capability(contract);
      if (!raw)
        break;
      auto [it, added] = complete.try_emplace(record, false);
      if (!added) {
        if (!it->second)
          return {registration_errc::inconsistent_type, record->id, record->name, {}, {}, contract};
        break;
      }
      path.push_back(record);
      const auto& binding = *static_cast<const cap::binding<cap::representation>*>(raw);
      if (!cap::representation::validate(binding))
        return {registration_errc::invalid_argument, record->id, record->name, {}, {}, contract};
      record = state.types.find(binding.data.native_id);
    }
    for (auto* done : path)
      complete[done] = true;
    path.clear();
  }
  return {};
}

} // namespace

build_diagnostic validate_registry(const registry_state& state) {
  if (auto diagnostic = state.types.validate_indices(); diagnostic.cause.failed())
    return diagnostic;
  for (const auto& entry : state.types) {
    const auto& stored = entry.second;
    for (const auto& edge : stored->bases()) {
      if (!state.types.find(edge.parent))
        return {
            registration_errc::missing_parent, stored->id, stored->name, {}, {}, {}, edge.parent};
    }

    if (!stored->members_valid()) {
      return {registration_errc::invalid_type, stored->id, stored->name};
    }

    for (const auto& nested : stored->nested_types()) {
      if (!nested.valid()) {
        return {registration_errc::invalid_type, stored->id, stored->name};
      }
      if (!state.types.find(nested.nested_type)) {
        return {registration_errc::missing_type,
                stored->id,
                stored->name,
                {},
                {},
                {},
                nested.nested_type};
      }
    }
  }

  return validate_representations(state);
}

} // namespace caors::meta::detail

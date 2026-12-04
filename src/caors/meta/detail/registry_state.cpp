// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "registry_state.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/error.h"
#include <algorithm>
#include <unordered_map>

#include "caors/meta/detail/type_access.h"

#include <utility>

namespace caors::meta::detail {
namespace {
auto field_key(const indexed_property& field) {
  return std::pair{field.host.value(), field.name.view()};
}
} // namespace

const indexed_property* registry_state::find_property(type_id host, string_name name) const {
  const auto key = std::pair{host.value(), name.view()};
  const auto it = std::ranges::lower_bound(inherited_properties, key, {}, field_key);
  return it != inherited_properties.end() && field_key(*it) == key ? &*it : nullptr;
}

build_diagnostic registry_state::freeze() {
  if (frozen.load(std::memory_order_relaxed))
    return {};
  // 按元素数量构造，允许调试迭代器控制块的分配失败向调用方传播。
  decltype(owned_candidates) index(0, owned_candidates.get_allocator());
  using declarations = cap::detail::owned_candidate_declarations;
  const auto key = type_id_of<declarations>();
  for (const auto& entry : types) {
    const auto& record = entry.second;
    const auto* declared = static_cast<const declarations*>(record->find_capability(key));
    if (declared)
      for (const auto& candidate : declared->entries)
        index.push_back({candidate.owner_key.value(), record.get()});
  }
  std::ranges::sort(index, {}, [](const indexed_owned_candidate& item) {
    return std::pair{item.owner_key, item.actual->id().value()};
  });
  decltype(inherited_properties) fields(0, inherited_properties.get_allocator());
  decltype(property_casts) casts(0, property_casts.get_allocator());
  for (const auto& [id, host] : types) {
    if (!host->parent_id())
      continue;
    const auto start = casts.size();
    bool castable = true;
    for (const type_record* owner = host.get(); owner; owner = find_type_record(*this, owner->parent_id())) {
      const auto depth = casts.size() - start;
      if (depth >= types.size())
        return {registration_errc::inconsistent_type, host->id(), host->name()};
      for (std::size_t i = 0; i < owner->property_count(); ++i) {
        auto* field = owner->property_at(i);
        fields.push_back({host->id(), field->name(), owner, field, start, depth, castable});
      }
      if (!owner->parent_id())
        break;
      const auto* cast = owner->parent_cast();
      castable = castable && cast && cast->valid();
      casts.push_back(cast ? *cast : parent_cast_ops{});
    }
  }
  std::ranges::sort(fields, {}, field_key);
  for (std::size_t i = 1; i < fields.size(); ++i) {
    if (field_key(fields[i - 1]) == field_key(fields[i])) {
      const auto* host = find_type_record(*this, fields[i].host);
      return {registration_errc::duplicate_field, host->id(), host->name(), fields[i].name};
    }
  }
  inherited_properties.swap(fields);
  property_casts.swap(casts);
  owned_candidates.swap(index);
  frozen.store(true, std::memory_order_release);
  return {};
}

type_record* find_type_record(registry_state& state, type_id id) {
  const auto position = state.types.find(id.value());
  if (position == state.types.end()) {
    return nullptr;
  }

  return position->second.get();
}

const type_record* find_type_record(const registry_state& state, type_id id) {
  const auto position = state.types.find(id.value());
  if (position == state.types.end()) {
    return nullptr;
  }

  return position->second.get();
}

namespace {

build_diagnostic validate_representations(const registry_state& state) {
  const auto contract = cap::contract_id<cap::representation>();
  std::unordered_map<const type_record*, bool> complete;
  std::vector<const type_record*> path;
  for (const auto& entry : state.types) {
    const type_record* record = entry.second.get();
    while (record) {
      auto* raw = record->find_capability(contract);
      if (!raw && record->descriptor())
        raw = record->descriptor()->find_capability(contract);
      if (!raw)
        break;
      auto [it, added] = complete.try_emplace(record, false);
      if (!added) {
        if (!it->second)
          return {
              registration_errc::inconsistent_type, record->id(), record->name(), {}, {}, contract};
        break;
      }
      path.push_back(record);
      const auto& binding = *static_cast<const cap::binding<cap::representation>*>(raw);
      if (!cap::representation::validate(binding))
        return {
            registration_errc::invalid_argument, record->id(), record->name(), {}, {}, contract};
      record = find_type_record(state, binding.data.native_id);
    }
    for (auto* done : path)
      complete[done] = true;
    path.clear();
  }
  return {};
}

} // namespace

build_diagnostic validate_registry(const registry_state& state) {
  for (const auto& [raw_id, stored] : state.types) {
    if (stored == nullptr || !stored->valid() || stored->id().value() != raw_id) {
      return {registration_errc::invalid_type, stored ? stored->id() : type_id{},
              stored ? stored->name() : string_name{}};
    }

    if (stored->parent_id() && !state.types.contains(stored->parent_id().value())) {
      return {registration_errc::missing_parent,
              stored->id(),
              stored->name(),
              {},
              {},
              {},
              stored->parent_id()};
    }

    if (stored->name()) {
      const auto name_position = state.names.find(stored->name());
      if (name_position == state.names.end() || name_position->second != stored.get()) {
        return {registration_errc::inconsistent_type, stored->id(), stored->name()};
      }
    }

    if (stored->guid()) {
      const auto guid_position = state.guids.find(stored->guid());
      if (guid_position == state.guids.end() || guid_position->second != stored.get()) {
        return {registration_errc::inconsistent_type, stored->id(), stored->name()};
      }
    }

    const parent_cast_ops* cast = stored->parent_cast();
    if (cast != nullptr && (!cast->valid() || cast->parent != stored->parent_id() ||
                            !state.types.contains(cast->parent.value()))) {
      return {
          registration_errc::invalid_type, stored->id(), stored->name(), {}, {}, {}, cast->parent};
    }

    if (!stored->members_valid()) {
      return {registration_errc::invalid_type, stored->id(), stored->name()};
    }

    for (std::size_t index = 0; index < stored->nested_type_count(); ++index) {
      const nested_type_data* nested_type = stored->nested_type_at(index);
      if (nested_type == nullptr || !nested_type->valid()) {
        return {registration_errc::invalid_type, stored->id(), stored->name()};
      }
      if (!state.types.contains(nested_type->nested_type.value())) {
        return {registration_errc::missing_type, stored->id(), stored->name(), {}, {}, {},
                nested_type->nested_type};
      }
    }
  }

  for (const auto& [index, stored] : state.cpp_types) {
    (void)index;
    if (stored == nullptr || find_type_record(state, stored->id()) != stored) {
      return {registration_errc::inconsistent_type};
    }
  }

  for (const auto& [name, stored] : state.names) {
    if (stored == nullptr || stored->name() != name) {
      return {registration_errc::inconsistent_type};
    }
  }

  for (const auto& [guid_value, stored] : state.guids) {
    if (stored == nullptr || stored->guid() != guid_value) {
      return {registration_errc::inconsistent_type};
    }
  }

  return validate_representations(state);
}

} // namespace caors::meta::detail

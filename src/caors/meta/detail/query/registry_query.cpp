// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../registry/registry_state.h"
#include "caors/meta/module.h"
#include "caors/meta/registry_ref.h"
#include "member_query.h"

#include "caors/meta/cap/owned_object.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/registry.h"

#include <algorithm>
#include <string_view>
#include <type_traits>

namespace caors::meta {

const detail::runtime_index& detail::member_index(const registry& owner) noexcept {
  return registry_access::state(owner)->index;
}

caors::vector<type> registry_ref::types() const& {
  caors::vector<type> result;
  if (registry_) {
    const auto& records = detail::registry_access::state(*registry_)->types;
    result.reserve(records.size());
    for (const auto& entry : records)
      result.push_back(detail::type_access::make(registry_.get(), entry.second.get()));
  }
  return result;
}

meta::module registry_ref::find_module(std::string_view name) const& {
  const auto key = string_name::find(name);
  return key ? find_module(*key) : module{};
}

meta::module registry_ref::find_module(string_name name) const& {
  if (!registry_ || !name)
    return {};
  const auto& modules = detail::registry_access::state(*registry_)->modules;
  const auto found = modules.find(name);
  return found == modules.end() ? module{} : module{registry_.get(), &found->second};
}

namespace {

template <typename T>
T* upcast_address(const detail::registry_state& state, type_id id, type_id base_id, T* value) {
  if (!id || !base_id)
    return nullptr;
  if (!value || id == base_id)
    return value;
  const auto* path = state.index.find_base(id, base_id);
  return path ? state.index.upcast(*path, value) : nullptr;
}

} // namespace

caors::vector<type> cap::detail::owned_candidates(const type& owner, type_id key) {
  caors::vector<type> result;
  const auto* registry = meta::detail::type_access::registry_of(owner);
  if (!registry || !key)
    return result;
  const auto& index = meta::detail::member_index(*registry);
  auto matches = std::ranges::equal_range(index.candidates(), key.value(), {},
                                          &meta::detail::indexed_owned_candidate::owner_key);
  for (const auto& entry : matches)
    result.push_back(meta::detail::type_access::make(registry, entry.actual));
  return result;
}

bool registry::contains(type_id id) const { return state_->types.find(id) != nullptr; }

type registry::find_type(type_id id) const {
  const auto* found = state_->types.find(id);
  if (found == nullptr) {
    return {};
  }

  return detail::type_access::make(this, found);
}

type registry::find_type(stable_type_id guid) const {
  if (!guid) {
    return {};
  }

  const auto* record = state_->types.find(guid);
  return record ? detail::type_access::make(this, record) : type{};
}

type registry::find_type(std::string_view name) const {
  std::optional<caors::string_name> interned_name = caors::string_name::find(name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_type(*interned_name);
}

type registry::find_type(caors::string_name name) const {
  const auto* record = state_->types.find(name);
  return record ? detail::type_access::make(this, record) : type{};
}

bool registry::is_a(type_id id, type_id base_id) const {
  if (!id || !base_id) {
    return false;
  }

  return id == base_id || state_->index.find_base(id, base_id);
}

const void* registry::upcast(type_id id, type_id base_id, const void* value) const {
  return upcast_address(*state_, id, base_id, value);
}

void* registry::upcast(type_id id, type_id base_id, void* value) const {
  return upcast_address(*state_, id, base_id, value);
}

std::size_t registry::size() const noexcept { return state_->types.size(); }

} // namespace caors::meta

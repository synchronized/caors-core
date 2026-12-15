// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/type/access.h"
#include "caors/meta/module.h"
#include "detail/registry/registry_state.h"

namespace caors::meta {
type registry_ref::resolve(type source) const& {
  if (!registry_ || !source)
    return {};
  const auto* descriptor = detail::type_access::native_of(source);
  return detail::make_type_view(registry_.get(), descriptor->id, descriptor);
}

type registry_ref::resolve(type_id id) const& {
  return registry_ ? registry_->find_type(id) : type{};
}
type registry_ref::resolve(stable_type_id id) const& {
  return registry_ ? registry_->find_type(id) : type{};
}
type registry_ref::resolve(std::string_view name) const& {
  return registry_ ? registry_->find_type(name) : type{};
}
type registry_ref::resolve(string_name name) const& {
  return registry_ ? registry_->find_type(name) : type{};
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

bool registry_ref::owns(const meta::type& type) const noexcept {
  return registry_ && type && detail::type_access::registry_of(type) == registry_.get();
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

} // namespace caors::meta

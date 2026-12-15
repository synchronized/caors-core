// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/type/access.h"
#include "caors/meta/module.h"
#include "caors/meta/registry.h"

namespace caors::meta {
type registry_ref::resolve(type source) const& {
  if (!registry_ || !source)
    return {};
  const auto* descriptor = detail::type_access::native_of(source);
  return detail::make_type_view(registry_.get(), descriptor->native_record.id, descriptor);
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

bool registry_ref::owns(const meta::type& type) const noexcept {
  return registry_ && type && detail::type_access::registry_of(type) == registry_.get();
}

} // namespace caors::meta

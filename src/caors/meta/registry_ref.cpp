// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/type_access.h"
#include "detail/registry_state.h"

namespace caors::meta {
type registry_ref::resolve(type source) const {
  if (!registry_ || !source)
    return {};
  const auto* descriptor = detail::type_access::data_of(source)->descriptor();
  return detail::make_type_view(*registry_, descriptor->id, descriptor->native_record());
}

type registry_ref::resolve(type_id id) const {
  return registry_ ? registry_->find_type(id) : type{};
}
type registry_ref::resolve(caors::guid id) const {
  return registry_ ? registry_->find_type(id) : type{};
}
type registry_ref::resolve(std::string_view name) const {
  return registry_ ? registry_->find_type(name) : type{};
}
type registry_ref::resolve(string_name name) const {
  return registry_ ? registry_->find_type(name) : type{};
}

base::vector<type> registry_ref::types() const {
  base::vector<type> result;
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
} // namespace caors::meta

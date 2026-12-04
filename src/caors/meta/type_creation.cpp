// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/annotated_construction.h"

#include "caors/meta/detail/type_access.h"
#include "caors/meta/native_type_ops.h"

#include "detail/registry_state.h"

namespace caors::meta {

namespace {
bool arguments_belong_to(type target, std::span<const argument> args) noexcept {
  const auto* registry = detail::type_access::registry_of(target);
  if (registry && registry->frozen()) {
    for (const auto& arg : args)
      if (detail::type_access::registry_of(arg.get_type()) != registry)
        return false;
  }
  return true;
}
} // namespace

const native_construction* type::find_construction(construction_source source,
                                                   std::span<const argument> args) const noexcept {
  if (!arguments_belong_to(*this, args))
    return nullptr;
  const native_construction* selected = nullptr;
  for (const auto& signature : constructions()) {
    if (signature.source() == source && signature.matches(args)) {
      if (selected)
        return nullptr;
      selected = &signature;
    }
  }
  return selected;
}

result<any> native_construction::invoke(type target, std::span<const argument> args,
                                        memory_resource* resource) const {
  if (!belongs_to(target))
    return unexpected{error{registration_errc::invalid_argument}};
  if (!arguments_belong_to(target, args) || !matches(args))
    return unexpected{error{registration_errc::invalid_type}};
  if (resource_factory_)
    return call_resource_factory(target, resource);
  return invoke_borrowed_(target, args, resource);
}

std::size_t type::size() const noexcept { return native_ ? native_->size : 0; }

std::size_t type::alignment() const noexcept { return native_ ? native_->alignment : 0; }

bool type::value_constructible() const noexcept {
  const auto* native = native_ops();
  return storage_ops() && native && native->value_construct;
}

} // namespace caors::meta

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/construction.h"
#include "caors/meta/value/detail/any_construction.h"
#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/type_access.h"
#include "caors/meta/native_type_ops.h"

#include "detail/registry_state.h"

namespace caors::meta {

result<any> construction::invoke(const registry_ref& registry, type target,
                                 std::span<any> arguments,
                                 caors::memory::memory_resource* resource) const {
  if (!registry.owns(target) || !belongs_to(target) || arguments.size() != parameters_.size())
    return unexpected{error{registration_errc::invalid_argument}};
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto actual = arguments[i].get_type();
    if (!registry.owns(actual) || actual.id() != parameters_[i].native)
      return unexpected{error{registration_errc::invalid_type}};
  }
  if (resource_factory_)
    return call_resource_factory(target, resource);
  return invoke_(std::move(target), arguments, resource);
}

result<any> construction::call_resource_factory(type target,
                                                caors::memory::memory_resource* resource) const {
  auto owned =
      detail::any_construction::adopt(target, resource_factory_(resource), resource, destroy_);
  if (!owned)
    return unexpected{error{registration_errc::invalid_argument}};
  return owned;
}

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

const construction* type::find_construction(construction_source source,
                                            std::span<const argument> args) const noexcept {
  if (!arguments_belong_to(*this, args))
    return nullptr;
  const construction* selected = nullptr;
  for (const auto& signature : constructions()) {
    if (signature.source() == source && signature.matches(args)) {
      if (selected)
        return nullptr;
      selected = &signature;
    }
  }
  return selected;
}

result<any> construction::invoke(type target, std::span<const argument> args,
                                 caors::memory::memory_resource* resource) const {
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

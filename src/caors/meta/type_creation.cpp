// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/type_creation.h"

#include "caors/meta/detail/type_access.h"
#include "caors/meta/value_ops.h"

#include "detail/registry_state.h"

namespace caors::meta {

any type::create(construction_source source, std::span<const argument> args,
                 memory::memory_resource* resource) const {
  const detail::layer_call_guard guard{*this};
  if (!guard || !valid())
    return {};
  const auto* registry = detail::type_access::registry_of(*this);
  if (registry && registry->frozen()) {
    for (const auto& arg : args)
      if (detail::type_access::registry_of(arg.get_type()) != registry)
        return {};
  }
  const native_construction* selected = nullptr;
  for (const auto& signature : constructions()) {
    if (signature.source() != source ||
        !(signature.matches_ ? signature.matches_(args) : args.empty()))
      continue;
    if (selected)
      return {};
    selected = &signature;
  }
  return selected ? selected->invoke_borrowed(*this, args, resource) : any{};
}

std::size_t type::size() const noexcept {
  const meta::value_storage_ops* storage = get_raw_ops<meta::value_storage_ops>();
  return storage != nullptr ? storage->layout.size : 0;
}

std::size_t type::alignment() const noexcept {
  const meta::value_storage_ops* storage = get_raw_ops<meta::value_storage_ops>();
  return storage != nullptr ? storage->layout.alignment : 0;
}

bool type::value_constructible() const noexcept {
  const meta::value_storage_ops* storage = get_raw_ops<meta::value_storage_ops>();
  return storage != nullptr && storage->ops.default_construct != nullptr &&
         storage->ops.destroy != nullptr;
}

bool type::constructible() const noexcept { return constructible(0); }

bool type::constructible(std::size_t argument_count) const noexcept {
  const detail::layer_call_guard guard{*this};
  if (!guard || !valid())
    return false;
  for (const auto& signature : constructions()) {
    if (signature.parameters().size() == argument_count &&
        (signature.source() == construction_source::constructor || !argument_count))
      return true;
  }
  return argument_count == 0 && value_constructible();
}

any type::create(memory::memory_resource* result_resource) const {
  return create(std::span<const meta::argument>{}, result_resource);
}

any type::create(std::span<const meta::argument> arguments,
                 memory::memory_resource* result_resource) const {
  const detail::layer_call_guard guard{*this};
  if (!guard || !valid()) {
    return {};
  }

  bool has_constructor = false;
  for (const auto& signature : constructions()) {
    if (signature.parameters().size() != arguments.size())
      continue;
    if (arguments.empty() && signature.source() == construction_source::factory)
      return create(construction_source::factory, {}, result_resource);
    has_constructor |= signature.source() == construction_source::constructor;
  }
  if (has_constructor)
    return create(construction_source::constructor, arguments, result_resource);
  return arguments.empty() ? create_value(result_resource) : any{};
}

any type::create_value(memory::memory_resource* result_resource) const {
  return valid() ? any::default_construct(*this, result_resource) : any{};
}

} // namespace caors::meta

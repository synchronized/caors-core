// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/construction.h"
#include "caors/meta/value/detail/any_construction.h"
#include "caors/meta/registry_ref.h"

#include "caors/meta/detail/construction/data.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/native_type_ops.h"

#include "detail/registry_state.h"

namespace caors::meta {

construction detail::project_member(type, const construction_data* first, std::size_t i) noexcept {
  return construction{first[i]};
}

construction_range type::constructions() const noexcept {
  const auto* record = detail::type_access::registered_data_of(*this);
  return record ? construction_range{*this, record->construction_records()} : construction_range{};
}

type_id construction::owner() const noexcept { return data_->owner_; }

std::span<const parameter_descriptor> construction::parameters() const noexcept {
  return data_->parameters_;
}

construction_source construction::source() const noexcept { return data_->source_; }

const metadata_set& construction::metadata() const noexcept { return data_->metadata_; }

bool construction::belongs_to(type target) const noexcept {
  const auto signatures = target.constructions();
  return target.id() == owner() && data_->index_ < signatures.size() &&
         signatures[data_->index_].data_ == data_;
}

bool construction::matches(std::span<const argument> args) const noexcept {
  return data_->matches_ ? data_->matches_(args) : args.empty();
}

result<any> construction::invoke(const registry_ref& registry, type target,
                                 std::span<any> arguments,
                                 caors::memory::memory_resource* resource) const {
  if (!registry.owns(target) || !belongs_to(target) ||
      arguments.size() != data_->parameters_.size())
    return unexpected{error{registration_errc::invalid_argument}};
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto actual = arguments[i].get_type();
    if (!registry.owns(actual) || actual.id() != data_->parameters_[i].native)
      return unexpected{error{registration_errc::invalid_type}};
  }
  if (data_->resource_factory_)
    return call_resource_factory(target, resource);
  return data_->invoke_(std::move(target), arguments, resource);
}

result<any> construction::call_resource_factory(type target,
                                                caors::memory::memory_resource* resource) const {
  auto owned = detail::any_construction::adopt(target, data_->resource_factory_(resource), resource,
                                               data_->destroy_);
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

std::optional<construction> type::find_construction(construction_source source,
                                                    std::span<const argument> args) const noexcept {
  if (!arguments_belong_to(*this, args))
    return std::nullopt;
  std::optional<construction> selected;
  for (const auto signature : constructions()) {
    if (signature.source() == source && signature.matches(args)) {
      if (selected)
        return std::nullopt;
      selected = signature;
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
  if (data_->resource_factory_)
    return call_resource_factory(target, resource);
  return data_->invoke_borrowed_(target, args, resource);
}

std::size_t type::size() const noexcept { return native_ ? native_->size : 0; }

std::size_t type::alignment() const noexcept { return native_ ? native_->alignment : 0; }

bool type::value_constructible() const noexcept {
  const auto* native = native_ops();
  return storage_ops() && native && native->value_construct;
}

} // namespace caors::meta

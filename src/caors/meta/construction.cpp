// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/construction.h"
#include "caors/meta/detail/construction/construction_record.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/registry.h"
#include "caors/meta/registry_ref.h"
#include "caors/meta/value/detail/any_construction.h"

#include <utility>

namespace caors::meta {
namespace {
// 冻结后，签名查找和借用实参调用都要求实参与目标属于同一注册代。
bool arguments_belong_to(const registry* registry, std::span<const argument> args) noexcept {
  if (!registry)
    return true;
  for (const auto& arg : args) {
    if (detail::type_access::registry_of(arg.get_type()) != registry)
      return false;
  }
  return true;
}
} // namespace

construction detail::member_projection<construction, detail::construction_record>::operator()(
    std::size_t index) const noexcept {
  return construction{first[index]};
}

construction_range::construction_range(const registry* context,
                                       std::span<const detail::construction_record> records) noexcept
    : base(records.size(), {records.data()}), registry_(context) {}

construction_range type::constructions() const noexcept {
  const auto* data = detail::type_access::registered_record_of(*this);
  return data ? construction_range{registry_, data->constructions()} : construction_range{};
}

construction_match_result construction_range::match(construction_source source,
                                                    std::span<const argument> args) const noexcept {
  if (!arguments_belong_to(registry_, args))
    return {match_kind::none, std::nullopt};
  construction_match_result selected{match_kind::none, std::nullopt};
  for (const auto candidate : *this) {
    if (candidate.source() == source && candidate.matches(args)) {
      if (selected)
        return {match_kind::ambiguous, std::nullopt};
      selected = {match_kind::exact, candidate};
    }
  }
  return selected;
}

type_id construction::owner() const noexcept { return record_->owner_; }

std::span<const parameter_descriptor> construction::parameters() const noexcept {
  return record_->parameters_;
}

construction_source construction::source() const noexcept { return record_->source_; }

const metadata_set& construction::metadata() const noexcept { return record_->metadata(); }

bool construction::belongs_to(type target) const noexcept {
  const auto signatures = target.constructions();
  return target.id() == owner() && record_->index_ < signatures.size() &&
         signatures[record_->index_].record_ == record_;
}

bool construction::matches(std::span<const argument> args) const noexcept {
  return record_->matches_ ? record_->matches_(args) : args.empty();
}

result<any> construction::invoke(type target, std::span<const argument> args,
                                 caors::memory_resource* resource) const {
  if (!belongs_to(target))
    return unexpected{error{registration_errc::invalid_argument}};
  if (!arguments_belong_to(detail::type_access::registry_of(target), args) || !matches(args))
    return unexpected{error{registration_errc::invalid_type}};
  if (record_->resource_factory_)
    return call_resource_factory(target, resource);
  return record_->invoke_borrowed_(target, args, resource);
}

result<any> construction::invoke(const registry_ref& registry, type target,
                                 std::span<any> arguments, caors::memory_resource* resource) const {
  if (!registry.owns(target) || !belongs_to(target) ||
      arguments.size() != record_->parameters_.size())
    return unexpected{error{registration_errc::invalid_argument}};
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto actual = arguments[i].get_type();
    if (!registry.owns(actual) || actual.id() != record_->parameters_[i].native)
      return unexpected{error{registration_errc::invalid_type}};
  }
  if (record_->resource_factory_)
    return call_resource_factory(target, resource);
  return record_->invoke_(std::move(target), arguments, resource);
}

result<any> construction::call_resource_factory(type target,
                                                caors::memory_resource* resource) const {
  auto owned = detail::any_construction::adopt(target, record_->resource_factory_(resource),
                                               resource, record_->destroy_);
  if (!owned)
    return unexpected{error{registration_errc::invalid_argument}};
  return owned;
}

} // namespace caors::meta

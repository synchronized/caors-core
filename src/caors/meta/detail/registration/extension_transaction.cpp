// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "extension_transaction.h"
#include "../registry/registry_state.h"
#include "../type/type_details.h"
#include "caors/meta/detail/type/descriptor.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace caors::meta::detail {
std::optional<std::size_t>
extension_transaction::previous_source(const detail::type_record& record,
                                       const build_diagnostic& key) const {
  for (std::size_t i = 0; i + 1 < batches.size(); ++i) {
    if (batches[i].record != &record)
      continue;
    for (const auto& entry : batches[i].batch.entries) {
      if (entry.property != key.property)
        continue;
      if (const auto* metadata = std::get_if<detail::metadata_entry>(&entry.payload)) {
        if (metadata->id == key.annotation)
          return i;
      } else if (std::get<cap::detail::capability_data>(entry.payload).key == key.capability) {
        return i;
      }
    }
  }
  return {};
}

extension_transaction::~extension_transaction() {
  for (auto it = batches.rbegin(); it != batches.rend(); ++it) {
    while (it->applied)
      it->batch.entries[--it->applied].undo(*it->record);
    if (it->created)
      state.types.rollback_insert(it->batch.native.native_record.id);
  }
}

build_diagnostic extension_transaction::apply(extension_queue& extensions) {
  batches.reserve(extensions.batches.size());
  for (auto& candidate : extensions.batches) {
    auto& batch = *candidate;
    auto& applied = batches.emplace_back(applied_batch{batch});
    const auto id = batch.native.native_record.id;
    build_diagnostic target{{}, id, batch.name};
    target.extension = batches.size() - 1;
    auto* record = state.types.find_mutable(id);
    if (!record) {
      auto implicit = make_type_record(id, batch.name, state.resource);
      auto status = implicit->set_static_data(&batch.native);
      if (status.ok())
        status = state.types.insert(implicit);
      if (status.failed()) {
        target.cause = status;
        return target;
      }
      record = state.types.find_mutable(id);
      applied.created = true;
    } else if (!record->descriptor || !record->descriptor->matches(batch.native)) {
      target.cause = registration_errc::inconsistent_type_model;
      target.name = record->name;
      return target;
    }
    applied.record = record;
    target.name = record->name;
    for (auto& entry : batch.entries) {
      auto location = target;
      if (auto status = entry.apply(*record, location); status.failed()) {
        location.cause = status;
        if (status == registration_errc::duplicate_component)
          location.previous_extension = previous_source(*record, location);
        return location;
      }
      ++applied.applied;
    }
  }
  return {};
}

error extension_entry::apply(type_record& record, build_diagnostic& location) {
  location.property = property;
  if (auto* annotation = std::get_if<metadata_entry>(&payload)) {
    location.annotation = annotation->id;
    auto* member = property ? record.mutable_find_property_ptr(property) : nullptr;
    if (property && !member)
      return registration_errc::invalid_field;
    auto& entries = (member ? member->mutable_metadata() : record.annotations()).entries_;
    if (std::ranges::find(entries, annotation->id, &metadata_entry::id) != entries.end())
      return registration_errc::duplicate_component;
    entries.push_back(std::move(*annotation));
  } else {
    auto& binding = std::get<cap::detail::capability_data>(payload);
    location.capability = binding.key;
    if (record.contains_capability(binding.key))
      return registration_errc::duplicate_component;
    record.ensure_details().capabilities.push_back(std::move(binding));
  }
  return {};
}

void extension_entry::undo(type_record& record) noexcept {
  if (auto* annotation = std::get_if<metadata_entry>(&payload)) {
    auto& entries = (property ? record.mutable_find_property_ptr(property)->mutable_metadata()
                              : record.annotations())
                        .entries_;
    *annotation = std::move(entries.back());
    entries.pop_back();
  } else {
    auto& bindings = record.ensure_details().capabilities;
    std::get<cap::detail::capability_data>(payload) = std::move(bindings.back());
    bindings.pop_back();
  }
}
} // namespace caors::meta::detail

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "../registry/registry_state.h"
#include "../type/type_details.h"
#include "caors/meta/registration/extension_builder.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace caors::meta::detail {
namespace {
struct applied_batch {
  detail::extension_batch& batch;
  detail::type_data* record{};
  std::size_t applied{};
  bool created{};
};

// 扩展后的记录也参与 Representation 等跨类型校验。失败或分配抛出时将载荷交还原候选。
struct extension_transaction {
  detail::registry_state& state;
  caors::vector<applied_batch> batches;

  std::optional<std::size_t> previous_source(const detail::type_data& record,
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

  ~extension_transaction() {
    for (auto it = batches.rbegin(); it != batches.rend(); ++it) {
      while (it->applied)
        it->batch.entries[--it->applied].undo(*it->record);
      if (it->created)
        state.types.rollback_insert(it->batch.native.id);
    }
  }
};
} // namespace

build_diagnostic publish_registry(registry_state& state, extension_queue* extensions) {
  extension_transaction transaction{state, {}};
  if (extensions) {
    transaction.batches.reserve(extensions->batches.size());
    for (auto& candidate : extensions->batches) {
      auto& batch = *candidate;
      auto& applied = transaction.batches.emplace_back(applied_batch{batch});
      const auto id = batch.native.id;
      build_diagnostic target{{}, id, batch.name};
      target.extension = transaction.batches.size() - 1;
      auto* record = state.types.find_mutable(id);
      if (!record) {
        detail::type_data implicit{id, batch.name, state.resource};
        auto status = implicit.set_static_data(&batch.native);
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
            location.previous_extension = transaction.previous_source(*record, location);
          return location;
        }
        ++applied.applied;
      }
    }
  }
  if (auto diagnostic = validate_registry(state); diagnostic.cause.failed())
    return diagnostic;
  if (auto diagnostic = state.freeze(); diagnostic.cause.failed())
    return diagnostic;
  transaction.batches.clear();
  return {};
}

error extension_entry::apply(type_data& record, build_diagnostic& location) {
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

void extension_entry::undo(type_data& record) noexcept {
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

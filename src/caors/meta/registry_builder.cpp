// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/registry_builder.h"
#include "detail/registry_state.h"

namespace caors::meta {
namespace {
struct applied_batch {
  detail::extension_batch& batch;
  detail::type_record* record{};
  std::size_t applied{};
  bool created{};
};

// 扩展后的记录也参与 Representation 等跨类型校验。失败或分配抛出时将载荷交还原候选。
struct extension_transaction {
  detail::registry_state& state;
  base::vector<applied_batch> batches;

  std::optional<std::size_t> previous_source(const detail::type_record& record,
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
      if (it->created) {
        state.names.erase(it->record->name());
        if (it->record->guid())
          state.guids.erase(it->record->guid());
        state.cpp_types.erase(std::type_index{it->batch.cpp_type});
        state.types.erase(it->batch.native.id.value());
      }
    }
  }
};
} // namespace

result<registry_ref, build_diagnostic> registry_builder::build() {
  if (!registry_)
    return unexpected{build_diagnostic{registration_errc::invalid_argument}};

  auto& state = *detail::registry_access::state(*registry_);
  extension_transaction transaction{state, {}};
  if (extensions_) {
    transaction.batches.reserve(extensions_->batches.size());
    for (auto& candidate : extensions_->batches) {
      auto& batch = *candidate;
      auto& applied = transaction.batches.emplace_back(applied_batch{batch});
      const auto id = batch.native.id;
      build_diagnostic target{{}, id, batch.name};
      target.extension = transaction.batches.size() - 1;
      auto* record = detail::find_type_record(state, id);
      if (!record) {
        detail::pending_type_record implicit{id, batch.name, state.resource};
        auto status = implicit.set_static_data(&batch.native);
        if (!status)
          status = registry_->commit_type(std::move(implicit), batch.cpp_type);
        if (status) {
          target.cause = status;
          return unexpected{target};
        }
        record = detail::find_type_record(state, id);
        applied.created = true;
      } else if (!record->descriptor() || !record->descriptor()->matches(batch.native)) {
        target.cause = registration_errc::inconsistent_type_model;
        target.name = record->name();
        return unexpected{target};
      }
      applied.record = record;
      target.name = record->name();
      for (auto& entry : batch.entries) {
        auto location = target;
        if (auto status = entry.apply(*record, location)) {
          location.cause = status;
          if (status == registration_errc::duplicate_component)
            location.previous_extension = transaction.previous_source(*record, location);
          return unexpected{location};
        }
        ++applied.applied;
      }
    }
  }
  if (auto diagnostic = detail::validate_registry(state); diagnostic.cause)
    return unexpected{diagnostic};
  if (auto diagnostic = state.freeze(); diagnostic.cause)
    return unexpected{diagnostic};
  transaction.batches.clear();
  extensions_.reset();
  return registry_ref{std::move(registry_)};
}
} // namespace caors::meta

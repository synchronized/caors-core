// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "type_store.h"
#include "../type/type_details.h"
#include "caors/base/config.h"
#include "caors/meta/detail/type/descriptor.h"

namespace caors::meta::detail {

const type_record* type_store::find(type_id id) const {
  auto it = records_.find(id.value());
  return it == records_.end() ? nullptr : it->second.get();
}

type_record* type_store::find_mutable(type_id id) {
  auto it = records_.find(id.value());
  return it == records_.end() ? nullptr : it->second.get();
}

const type_record* type_store::find(string_name name) const {
  auto it = names_.find(name);
  return it == names_.end() ? nullptr : it->second;
}

const type_record* type_store::find(stable_type_id id) const {
  auto it = stable_ids_.find(id);
  return it == stable_ids_.end() ? nullptr : it->second;
}

void type_store::rollback_insert(type_id id) noexcept {
  if (auto* record = find_mutable(id)) {
    if (record->name)
      names_.erase(record->name);
    if (record->stable_id)
      stable_ids_.erase(record->stable_id);
    records_.erase(id.value());
  }
}

error type_store::check_insert(const type_record& candidate) const {
  if (auto status = candidate.validate(); status.failed())
    return status;
  if (const auto* existing = find(candidate.id)) {
    return (!existing->descriptor || !candidate.descriptor ||
            !existing->descriptor->matches(*candidate.descriptor))
               ? error{registration_errc::inconsistent_type_model}
               : error{registration_errc::duplicate_id};
  }

  if (candidate.name && names_.contains(candidate.name)) {
    return {registration_errc::duplicate_name};
  }

  if (candidate.stable_id && stable_ids_.contains(candidate.stable_id)) {
    return {registration_errc::duplicate_guid};
  }

  return {};
}

error type_store::insert(type_record_ptr& pending) {
  if (!pending || pending->resource() != resource_)
    return registration_errc::invalid_argument;
  if (auto status = check_insert(*pending); status.failed())
    return status;

  auto [position, inserted] = records_.try_emplace(pending->id.value());
  if (!inserted)
    return registration_errc::duplicate_id;

  // 空槽仅在串行构建中可见。失败时只撤销本次插入，候选仍归草稿所有。
  struct rollback {
    type_store& store;
    decltype(records_)::iterator slot;
    type_record* candidate;
    bool named = false;
    bool identified = false;
    ~rollback() {
      if (slot->second)
        return;
      if (identified)
        store.stable_ids_.erase(candidate->stable_id);
      if (named)
        store.names_.erase(candidate->name);
      store.records_.erase(slot);
    }
  } undo{*this, position, pending.get()};

  if (pending->name) {
    undo.named = names_.try_emplace(pending->name, pending.get()).second;
    if (!undo.named)
      return registration_errc::duplicate_name;
  }
  if (pending->stable_id) {
    undo.identified = stable_ids_.try_emplace(pending->stable_id, pending.get()).second;
    if (!undo.identified)
      return registration_errc::duplicate_guid;
  }
  // 整理是移交前最后一个可能分配的步骤，失败仍由上面的守卫撤销索引。
  if (pending->details_ && pending->details_->methods)
    pending->details_->methods->finish();
  position->second = std::move(pending);
  return {};
}

build_diagnostic type_store::validate_indices() const {
  for (const auto& [key, stored] : records_) {
    if (!stored || !stored->valid() || stored->id.value() != key)
      return {registration_errc::invalid_type};
    if ((stored->name && find(stored->name) != stored.get()) ||
        (stored->stable_id && find(stored->stable_id) != stored.get()))
      return {registration_errc::inconsistent_type, stored->id, stored->name};
  }
  for (const auto& [name, stored] : names_) {
    if (stored == nullptr || stored->name != name) {
      return {registration_errc::inconsistent_type};
    }
  }

  for (const auto& [guid_value, stored] : stable_ids_) {
    if (stored == nullptr || stored->stable_id != guid_value) {
      return {registration_errc::inconsistent_type};
    }
  }

  return {};
}

} // namespace caors::meta::detail

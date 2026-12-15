// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "type_store.h"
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

error type_store::insert(type_record& candidate) {
  if (auto status = check_insert(candidate); status.failed())
    return status;
  candidate.rebind_resource(resource_);
  auto record = caors::make_unique<type_record>(resource_);
  auto [position, inserted] = records_.try_emplace(candidate.id.value(), std::move(record));
  if (!inserted) {
    return {registration_errc::duplicate_id};
  }

  type_record* stored = position->second.get();
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if (candidate.name)
      names_.emplace(candidate.name, stored);
    if (candidate.stable_id)
      stable_ids_.emplace(candidate.stable_id, stored);
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    // 索引节点可能分别分配，完整发布前必须同时撤销已写入的索引与记录。
    if (candidate.stable_id)
      stable_ids_.erase(candidate.stable_id);
    if (candidate.name)
      names_.erase(candidate.name);
    records_.erase(position);
    throw;
  }
#endif

  // 所有索引均已分配，以无异常移动移交完整候选。
  *stored = std::move(candidate);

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

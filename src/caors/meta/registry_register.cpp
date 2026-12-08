// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/config.h"
#include "caors/meta/error.h"
#include "detail/registry_state.h"

#include "caors/meta/detail/pending_type.h"
#include "caors/meta/registry.h"

#include <mutex>
#include <utility>

namespace caors::meta {
namespace {

error check_dependencies(const registry& registry, const detail::type_data& candidate) {
  for (const auto& base : candidate.bases())
    if (!registry.contains(base.parent))
      return registration_errc::missing_parent;
  for (const auto& nested : candidate.nested_types())
    if (!nested.valid() || !registry.contains(nested.nested_type))
      return registration_errc::missing_type;
  return {};
}

[[nodiscard]] error insert_type(detail::registry_state& state, detail::type_data& candidate) {
  auto record = memory::make_unique<detail::type_data>(state.resource);
  auto [position, inserted] = state.types.try_emplace(candidate.id.value(), std::move(record));
  if (!inserted) {
    return {registration_errc::duplicate_id};
  }

  detail::type_data* stored = position->second.get();
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if (candidate.name)
      state.names.emplace(candidate.name, stored);
    if (candidate.guid)
      state.guids.emplace(candidate.guid, stored);
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    // 索引节点可能分别分配，完整发布前必须同时撤销已写入的索引与记录。
    if (candidate.guid)
      state.guids.erase(candidate.guid);
    if (candidate.name)
      state.names.erase(candidate.name);
    state.types.erase(position);
    throw;
  }
#endif

  // 所有索引均已分配，持锁期间以无异常移动移交完整候选。
  *stored = std::move(candidate);

  return {};
}

[[nodiscard]] error validate_pending_type_locked(const detail::registry_state& state,
                                                 const detail::type_data& candidate,
                                                 error dependency_error) {
  if (!candidate.valid() || !candidate.id) {
    return {registration_errc::invalid_type};
  }

  if (state.frozen) {
    return {registration_errc::frozen};
  }

  if (dependency_error)
    return dependency_error;

  if (state.types.contains(candidate.id.value())) {
    const detail::type_data* existing = detail::find_type_data(state, candidate.id);
    return existing && (!existing->descriptor || !candidate.descriptor ||
                        !existing->descriptor->matches(*candidate.descriptor))
               ? error{registration_errc::inconsistent_type_model}
               : error{registration_errc::duplicate_id};
  }

  if (candidate.name && state.names.contains(candidate.name)) {
    return {registration_errc::duplicate_name};
  }

  if (candidate.guid && state.guids.contains(candidate.guid)) {
    return {registration_errc::duplicate_guid};
  }

  return {};
}

error insert_pending_type(detail::registry_state& state, detail::pending_type& pending,
                          error dependency_error) {
  error status = pending.validate();
  if (status) {
    return status;
  }

  if (dependency_error)
    return dependency_error;

  auto& candidate = pending.data();
  std::lock_guard lock(state.mutex);
  status = validate_pending_type_locked(state, candidate, {});
  if (status)
    return status;
  candidate.rebind_resource(state.resource);
  return insert_type(state, candidate);
}

} // namespace

error registry::validate_type(const detail::pending_type& pending) const {
  error status = pending.validate();
  if (status) {
    return status;
  }

  const detail::type_data& candidate = pending.data();
  const auto dependency_error = check_dependencies(*this, candidate);

  std::lock_guard lock(state_->mutex);
  return validate_pending_type_locked(*state_, candidate, dependency_error);
}

error registry::commit_type(detail::pending_type pending) {
  const auto dependency_error = check_dependencies(*this, pending.data());
  return insert_pending_type(*state_, pending, dependency_error);
}

error registry::stage_type(detail::pending_type& pending) {
  return insert_pending_type(*state_, pending, {});
}

} // namespace caors::meta

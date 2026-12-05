// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/config.h"
#include "caors/meta/error.h"
#include "detail/registry_state.h"

#include "caors/meta/detail/pending_type.h"
#include "caors/meta/registry.h"

#include <algorithm>
#include <mutex>
#include <optional>
#include <typeindex>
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

[[nodiscard]] std::optional<type_id> find_existing_type_id(const detail::registry_state& state,
                                                           const detail::type_data& type,
                                                           error& conflict) {
  std::optional<type_id> existing_id;

  const auto merge_candidate = [&](const detail::type_data* candidate, error result) {
    if (candidate == nullptr || !candidate->id) {
      conflict = {registration_errc::invalid_type};
      return false;
    }

    const type_id candidate_id = candidate->id;
    if (existing_id.has_value() && *existing_id != candidate_id) {
      conflict = result;
      return false;
    }

    existing_id = candidate_id;
    return true;
  };

  if (type.id) {
    const auto position = state.types.find(type.id.value());
    if (position != state.types.end() &&
        !merge_candidate(position->second.get(), {registration_errc::duplicate_id})) {
      return std::nullopt;
    }
  }

  if (type.name) {
    const auto name_position = state.names.find(type.name);
    if (name_position != state.names.end() &&
        !merge_candidate(name_position->second, {registration_errc::duplicate_name})) {
      return std::nullopt;
    }
  }

  if (type.guid) {
    const auto guid_position = state.guids.find(type.guid);
    if (guid_position != state.guids.end() &&
        !merge_candidate(guid_position->second, {registration_errc::duplicate_guid})) {
      return std::nullopt;
    }
  }

  return existing_id;
}

[[nodiscard]] error duplicate_identity_error(const detail::registry_state& state,
                                             const detail::type_data& type, type_id existing_id) {
  if (type.name) {
    const auto name_position = state.names.find(type.name);
    if (name_position != state.names.end() && name_position->second != nullptr &&
        name_position->second->id == existing_id) {
      return {registration_errc::duplicate_name};
    }
  }

  if (type.guid) {
    const auto guid_position = state.guids.find(type.guid);
    if (guid_position != state.guids.end() && guid_position->second != nullptr &&
        guid_position->second->id == existing_id) {
      return {registration_errc::duplicate_guid};
    }
  }

  return {registration_errc::invalid_type};
}

[[nodiscard]] error merge_type_data(detail::registry_state& state, detail::type_data& stored,
                                      const detail::type_data& incoming,
                                      bool dependencies_valid) {
  if (!incoming.valid() || !incoming.id || incoming.id != stored.id) {
    return {registration_errc::invalid_type};
  }

  bool changed = false;

  if (incoming.parent_id()) {
    if (!state.types.contains(incoming.parent_id().value()) && !dependencies_valid) {
      return {registration_errc::missing_parent};
    }

    if (stored.parent_id() && stored.parent_id() != incoming.parent_id()) {
      return {registration_errc::invalid_type};
    }

    if (!stored.parent_id()) {
      stored.set_parent_id(incoming.parent_id());
      changed = true;
    }
  }

  if (incoming.name) {
    const auto name_position = state.names.find(incoming.name);
    if (name_position != state.names.end() && name_position->second != &stored) {
      return {registration_errc::duplicate_name};
    }

    if (stored.name && stored.name != incoming.name) {
      return {registration_errc::invalid_type};
    }

    if (!stored.name) {
      stored.name = incoming.name;
      state.names.emplace(stored.name, &stored);
      changed = true;
    }
  }

  if (incoming.guid) {
    const auto guid_position = state.guids.find(incoming.guid);
    if (guid_position != state.guids.end() && guid_position->second != &stored) {
      return {registration_errc::duplicate_guid};
    }

    if (stored.guid && stored.guid != incoming.guid) {
      return {registration_errc::invalid_type};
    }

    if (!stored.guid) {
      stored.guid = incoming.guid;
      state.guids.emplace(stored.guid, &stored);
      changed = true;
    }
  }

  return changed ? error{} : error{registration_errc::duplicate_id};
}

[[nodiscard]] error insert_type(detail::registry_state& state,
                                memory::unique_ptr<detail::type_data> record, type_id* stored_id,
                                const std::type_info* cpp_type = nullptr) {
  const type_id id = record->id;
  auto [position, inserted] = state.types.try_emplace(id.value(), std::move(record));
  if (!inserted) {
    return {registration_errc::duplicate_id};
  }

  detail::type_data* stored = position->second.get();
#if CAORS_HAS_EXCEPTIONS
  try {
#endif
    if (stored->name)
      state.names.emplace(stored->name, stored);
    if (stored->guid)
      state.guids.emplace(stored->guid, stored);
    if (cpp_type)
      state.cpp_types.emplace(std::type_index{*cpp_type}, stored);
#if CAORS_HAS_EXCEPTIONS
  } catch (...) {
    // 索引节点可能分别分配，完整发布前必须同时撤销已写入的索引与记录。
    if (stored->guid)
      state.guids.erase(stored->guid);
    if (stored->name)
      state.names.erase(stored->name);
    state.types.erase(position);
    throw;
  }
#endif

  if (stored_id != nullptr) {
    *stored_id = id;
  }

  return {};
}

[[nodiscard]] error store_new_type(detail::registry_state& state, detail::type_data&& incoming,
                                   type_id* stored_id = nullptr, bool dependencies_valid = false) {
  if (!incoming.valid() || !incoming.id) {
    return {registration_errc::invalid_type};
  }

  if (state.types.contains(incoming.id.value())) {
    return {registration_errc::duplicate_id};
  }

  if (incoming.parent_id() && !state.types.contains(incoming.parent_id().value()) &&
      !dependencies_valid) {
    return {registration_errc::missing_parent};
  }

  for (const auto& nested : incoming.nested_types()) {
    if (!nested.valid()) {
      return {registration_errc::invalid_type};
    }

    if (!state.types.contains(nested.nested_type.value()) && !dependencies_valid) {
      return {registration_errc::missing_type};
    }
  }

  if (incoming.name && state.names.contains(incoming.name)) {
    return {registration_errc::duplicate_name};
  }

  if (incoming.guid && state.guids.contains(incoming.guid)) {
    return {registration_errc::duplicate_guid};
  }

  incoming.rebind_resource(state.resource);

  return insert_type(state,
                     memory::make_unique<detail::type_data>(state.resource, std::move(incoming)),
                     stored_id);
}

[[nodiscard]] error store_native_descriptor(detail::registry_state& state,
                                            const detail::native_type_descriptor& fallback) {
  if (!fallback.id) {
    return {registration_errc::invalid_type};
  }

  detail::type_data* stored = detail::find_type_data(state, fallback.id);
  if (stored == nullptr) {
    return {registration_errc::missing_type};
  }

  if (fallback.conflicts_with_name(stored->name)) {
    return {registration_errc::inconsistent_type};
  }
  if (stored->guid && fallback.guid && stored->guid != fallback.guid) {
    return {registration_errc::inconsistent_type};
  }

  if (!stored->name && fallback.name) {
    if (state.names.contains(fallback.name)) {
      return {registration_errc::duplicate_name};
    }
    stored->name = fallback.name;
    state.names.emplace(stored->name, stored);
  }
  if (!stored->guid && fallback.guid) {
    if (state.guids.contains(fallback.guid)) {
      return {registration_errc::duplicate_guid};
    }
    stored->guid = fallback.guid;
    state.guids.emplace(stored->guid, stored);
  }

  if (stored->descriptor) {
    if (!stored->descriptor->matches(fallback)) {
      return {registration_errc::inconsistent_type_model};
    }

    return {};
  }

  stored->descriptor = &fallback;
  return {};
}

[[nodiscard]] error register_type_impl(detail::registry_state& state, detail::type_data type,
                                       type_id* stored_id = nullptr,
                                       bool dependencies_valid = false) {
  if (!type.valid() || !type.id) {
    return {registration_errc::invalid_type};
  }

  std::lock_guard lock(state.mutex);
  if (state.frozen) {
    return {registration_errc::frozen};
  }
  error conflict{};
  const std::optional<type_id> existing_id = find_existing_type_id(state, type, conflict);
  if (conflict) {
    return conflict;
  }

  if (existing_id.has_value()) {
    detail::type_data* existing = detail::find_type_data(state, *existing_id);
    if (existing == nullptr) {
      return {registration_errc::invalid_type};
    }

    const error status = merge_type_data(state, *existing, type, dependencies_valid);
    if (status == registration_errc::invalid_type) {
      return duplicate_identity_error(state, type, *existing_id);
    }

    if (stored_id != nullptr) {
      *stored_id = existing->id;
    }

    return status;
  }

  return store_new_type(state, std::move(type), stored_id, dependencies_valid);
}

[[nodiscard]] error validate_pending_type_locked(const detail::registry_state& state,
                                                 const detail::type_data& candidate,
                                                 const std::type_info& cpp_type,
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

  const std::type_index cpp_index{cpp_type};
  if (state.cpp_types.contains(cpp_index)) {
    return {registration_errc::invalid_type};
  }

  if (candidate.name && state.names.contains(candidate.name)) {
    return {registration_errc::duplicate_name};
  }

  if (candidate.guid && state.guids.contains(candidate.guid)) {
    return {registration_errc::duplicate_guid};
  }

  return {};
}

error insert_pending_type(detail::registry_state& state, detail::pending_type&& pending,
                          const std::type_info& cpp_type, error dependency_error) {
  error status = pending.validate();
  if (status) {
    return status;
  }

  if (dependency_error)
    return dependency_error;

  auto record =
      memory::make_unique<detail::type_data>(state.resource, std::move(pending).release());
  record->rebind_resource(state.resource);
  std::lock_guard lock(state.mutex);
  status = validate_pending_type_locked(state, *record, cpp_type, {});
  if (status)
    return status;
  return insert_type(state, std::move(record), nullptr, &cpp_type);
}

} // namespace

error registry::register_type(type_id id, string_name name, caors::guid guid, type_id parent_id) {
  const bool dependencies_valid = !parent_id || contains(parent_id);
  if (!dependencies_valid) {
    return {registration_errc::missing_parent};
  }
  return register_type_impl(*state_, detail::type_data{id, name, guid, parent_id}, nullptr,
                            dependencies_valid);
}

error registry::validate_type(const detail::pending_type& pending,
                              const std::type_info& cpp_type) const {
  error status = pending.validate();
  if (status) {
    return status;
  }

  const detail::type_data& candidate = pending.data();
  const auto dependency_error = check_dependencies(*this, candidate);

  std::lock_guard lock(state_->mutex);
  return validate_pending_type_locked(*state_, candidate, cpp_type, dependency_error);
}

error registry::commit_type(detail::pending_type pending, const std::type_info& cpp_type) {
  const auto dependency_error = check_dependencies(*this, pending.data());
  return insert_pending_type(*state_, std::move(pending), cpp_type, dependency_error);
}

error registry::stage_type(detail::pending_type pending, const std::type_info& cpp_type) {
  return insert_pending_type(*state_, std::move(pending), cpp_type, {});
}

error registry::install_native_descriptor(const detail::native_type_descriptor& fallback) {
  std::lock_guard lock(state_->mutex);
  if (state_->frozen) {
    return {registration_errc::frozen};
  }
  if (!fallback.id) {
    return {registration_errc::invalid_type};
  }

  return store_native_descriptor(*state_, fallback);
}

error registry::set_type_guid(type_id id, caors::guid guid) {
  if (!id) {
    return {registration_errc::invalid_type};
  }

  std::lock_guard lock(state_->mutex);
  if (state_->frozen) {
    return {registration_errc::frozen};
  }
  detail::type_data* stored = detail::find_type_data(*state_, id);
  if (stored == nullptr) {
    return {registration_errc::invalid_type};
  }

  if (!guid) {
    return {registration_errc::duplicate_id};
  }

  if (stored->guid) {
    return stored->guid == guid ? error{registration_errc::duplicate_id}
                                  : error{registration_errc::invalid_type};
  }

  if (state_->guids.contains(guid)) {
    return {registration_errc::duplicate_guid};
  }

  stored->guid = guid;
  state_->guids.emplace(guid, stored);
  return {};
}

error registry::register_cpp_type_info(const std::type_info& info, type_id id) {
  if (!id) {
    return {registration_errc::invalid_type};
  }

  std::lock_guard lock(state_->mutex);
  if (state_->frozen) {
    return {registration_errc::frozen};
  }
  if (!state_->types.contains(id.value())) {
    return {registration_errc::missing_type};
  }

  const std::type_index index{info};
  const auto position = state_->cpp_types.find(index);
  if (position != state_->cpp_types.end()) {
    return position->second != nullptr && position->second->id == id
               ? error{}
               : error{registration_errc::invalid_type};
  }

  detail::type_data* stored = detail::find_type_data(*state_, id);
  if (stored == nullptr) {
    return {registration_errc::missing_type};
  }

  state_->cpp_types.emplace(index, stored);
  return {};
}

error registry::set_type_parent(type_id id, type_id parent_id) {
  return set_type_parent(id, parent_id, {});
}

error registry::set_type_parent(type_id id, type_id parent_id, detail::parent_cast_ops cast) {
  if (!id) {
    return {registration_errc::invalid_type};
  }

  if (!parent_id || !contains(parent_id)) {
    return {registration_errc::missing_parent};
  }

  std::lock_guard lock(state_->mutex);
  if (state_->frozen) {
    return {registration_errc::frozen};
  }
  detail::type_data* stored = detail::find_type_data(*state_, id);
  if (stored == nullptr) {
    return {registration_errc::invalid_type};
  }

  if (cast.parent && cast.parent != parent_id) {
    return {registration_errc::invalid_type};
  }

  bool changed = false;
  if (stored->parent_id()) {
    if (stored->parent_id() != parent_id) {
      return {registration_errc::invalid_type};
    }
  } else {
    stored->set_parent_id(parent_id);
    changed = true;
  }

  if (cast.valid()) {
    const detail::parent_cast_ops* existing_cast = stored->parent_cast();
    if (existing_cast != nullptr) {
      if (existing_cast->parent != parent_id || existing_cast->const_upcast != cast.const_upcast ||
          existing_cast->mutable_upcast != cast.mutable_upcast) {
        return {registration_errc::invalid_type};
      }
    } else {
      stored->set_parent_cast(cast);
      changed = true;
    }
  }

  return changed ? error{} : error{registration_errc::duplicate_id};
}

} // namespace caors::meta

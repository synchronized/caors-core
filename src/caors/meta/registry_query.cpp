// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/registry_state.h"

#include "caors/meta/cap/owned_object.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/registry.h"

#include <algorithm>
#include <string_view>
#include <type_traits>

namespace caors::meta {
namespace {

const detail::type_data* find_record(const detail::registry_state& state, type_id id) {
  return detail::read_registry_state(
      state, [id](const auto& data) { return detail::find_type_data(data, id); });
}

template <typename T>
T* upcast_address(const detail::registry_state& state, type_id id, type_id base_id, T* value) {
  if (!id || !base_id)
    return nullptr;
  if (!value || id == base_id)
    return value;
  if (state.frozen.load(std::memory_order_acquire)) {
    const auto* path = state.find_base(id, base_id);
    return path ? state.upcast(*path, value) : nullptr;
  }
  while (value && id != base_id) {
    const auto* record = find_record(state, id);
    const auto* cast = record ? record->parent_cast() : nullptr;
    if (!cast || cast->parent != record->parent_id())
      return nullptr;
    if constexpr (std::is_const_v<T>)
      value = cast->const_upcast(value);
    else
      value = cast->mutable_upcast(value);
    id = cast->parent;
  }
  return value;
}

} // namespace

containers::vector<type> cap::detail::owned_candidates(const type& owner, type_id key) {
  containers::vector<type> result;
  const auto* registry = meta::detail::type_access::registry_of(owner);
  if (!registry || !key)
    return result;
  bool ordered = false;
  meta::detail::read_registry_state(
      *meta::detail::registry_access::state(*registry), [&](const auto& state) {
        if (state.frozen.load(std::memory_order_relaxed)) {
          auto matches =
              std::ranges::equal_range(state.owned_candidates, key.value(), {},
                                       &meta::detail::indexed_owned_candidate::owner_key);
          for (const auto& entry : matches)
            result.push_back(meta::detail::type_access::make(registry, entry.actual));
          ordered = true;
        } else {
          // 兼容旧的可变 Registry：只在冻结前读取登记声明。
          const auto declarations_key = type_id_of<owned_candidate_declarations>();
          for (const auto& entry : state.types) {
            const auto& record = *entry.second;
            const auto* declared = static_cast<const owned_candidate_declarations*>(
                record.find_capability(declarations_key));
            if (declared && declared->find(key))
              result.push_back(meta::detail::type_access::make(registry, &record));
          }
        }
      });
  if (!ordered)
    std::ranges::sort(result, {}, [](const type& t) { return t.id().value(); });
  return result;
}

bool registry::contains(type_id id) const { return find_record(*state_, id) != nullptr; }

type registry::find_type(type_id id) const {
  const auto* found = find_record(*state_, id);
  if (found == nullptr) {
    return {};
  }

  return detail::type_access::make(this, found);
}

type registry::find_type(identity::guid guid) const {
  if (!guid) {
    return {};
  }

  const detail::type_data* record =
      detail::read_registry_state(*state_, [guid](const auto& state) {
        const auto position = state.guids.find(guid);
        return position != state.guids.end() ? position->second : nullptr;
      });
  return record ? detail::type_access::make(this, record) : type{};
}

type registry::find_type(const std::type_info& info) const {
  const std::type_index index{info};
  const detail::type_data* record =
      detail::read_registry_state(*state_, [index](const auto& state) {
        const auto position = state.cpp_types.find(index);
        return position != state.cpp_types.end() ? position->second : nullptr;
      });
  return record ? detail::type_access::make(this, record) : type{};
}

type registry::find_type(std::string_view name) const {
  std::optional<identity::string_name> interned_name = identity::string_name::find(name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_type(*interned_name);
}

type registry::find_type(identity::string_name name) const {
  const detail::type_data* record =
      detail::read_registry_state(*state_, [name](const auto& state) {
        const auto position = state.names.find(name);
        return position != state.names.end() ? position->second : nullptr;
      });
  return record ? detail::type_access::make(this, record) : type{};
}

bool registry::is_a(type_id id, type_id base_id) const {
  if (!id || !base_id) {
    return false;
  }

  if (state_->frozen.load(std::memory_order_acquire))
    return id == base_id || state_->find_base(id, base_id);
  type_id current_id = id;
  while (current_id) {
    if (current_id == base_id) {
      return true;
    }

    const auto* found = find_record(*state_, current_id);
    if (found == nullptr) {
      return false;
    }

    current_id = found->parent_id();
  }

  return false;
}

const void* registry::upcast(type_id id, type_id base_id, const void* value) const {
  return upcast_address(*state_, id, base_id, value);
}

void* registry::upcast(type_id id, type_id base_id, void* value) const {
  return upcast_address(*state_, id, base_id, value);
}

std::size_t registry::size() const noexcept {
  return detail::read_registry_state(*state_, [](const auto& state) { return state.types.size(); });
}

} // namespace caors::meta

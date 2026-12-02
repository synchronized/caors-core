// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/registry_state.h"

#include "caors/meta/cap/owned_object.h"
#include "caors/meta/detail/type_access.h"
#include "caors/meta/registry.h"

#include <algorithm>
#include <string_view>

namespace caors::meta {
namespace {

struct found_record {
  const detail::type_record* record = nullptr;
  std::shared_ptr<detail::registry_layer_state> layer{};
};

[[nodiscard]] found_record find_record(const detail::registry_snapshot& snapshot, type_id id) {
  for (const auto& layer : snapshot.layers()) {
    const detail::type_record* record = detail::read_layer_state(
        *layer, [id](const auto& state) { return detail::find_type_record(state, id); });
    if (record != nullptr) {
      return {record, layer};
    }
  }
  return {};
}

} // namespace

base::vector<type> cap::detail::owned_candidates(const type& owner, capability_key key) {
  base::vector<type> result;
  const auto* registry = meta::detail::type_access::registry_of(owner);
  if (!registry || !key)
    return result;
  const auto snapshot = meta::detail::registry_access::snapshot(*registry);
  bool ordered = false;
  for (const auto& layer : snapshot->layers()) {
    meta::detail::read_layer_state(*layer, [&](const auto& state) {
      if (state.frozen.load(std::memory_order_relaxed)) {
        auto matches = std::ranges::equal_range(state.owned_candidates, key.value(), {},
                                                &meta::detail::indexed_owned_candidate::owner_key);
        for (const auto& entry : matches)
          result.push_back(meta::detail::type_access::make(registry, entry.actual, layer));
        ordered = snapshot->layers().size() == 1;
      } else {
        // 兼容旧的可变 Registry：只在冻结前读取登记声明。
        const auto declarations_key = capability_key_of<owned_candidate_declarations>();
        for (const auto& entry : state.types) {
          const auto& record = *entry.second;
          const auto* declared = static_cast<const owned_candidate_declarations*>(
              record.find_capability(declarations_key));
          if (declared && declared->find(key))
            result.push_back(meta::detail::type_access::make(registry, &record, layer));
        }
      }
    });
  }
  if (!ordered)
    std::ranges::sort(result, {}, [](const type& t) { return t.id().value(); });
  return result;
}

bool registry::contains(type_id id) const {
  const auto snapshot = capture_snapshot();
  return find_record(*snapshot, id).record != nullptr;
}

type registry::find_type(type_id id) const {
  const auto snapshot = capture_snapshot();
  const found_record found = find_record(*snapshot, id);
  if (found.record == nullptr) {
    return {};
  }

  return detail::type_access::make(this, found.record, found.layer);
}

type registry::find_type(base::type_guid guid) const {
  if (!guid) {
    return {};
  }

  const auto snapshot = capture_snapshot();
  for (const auto& layer : snapshot->layers()) {
    const detail::type_record* record = detail::read_layer_state(*layer, [guid](const auto& state) {
      const auto position = state.guids.find(guid.value);
      return position != state.guids.end() ? position->second : nullptr;
    });
    if (record != nullptr) {
      return detail::type_access::make(this, record, layer);
    }
  }
  return {};
}

type registry::find_type(const std::type_info& info) const {
  const auto snapshot = capture_snapshot();
  for (const auto& layer : snapshot->layers()) {
    const std::type_index index{info};
    const detail::type_record* record =
        detail::read_layer_state(*layer, [index](const auto& state) {
          const auto position = state.cpp_types.find(index);
          return position != state.cpp_types.end() ? position->second : nullptr;
        });
    if (record != nullptr) {
      return detail::type_access::make(this, record, layer);
    }
  }
  return {};
}

type registry::find_type(std::string_view name) const {
  std::optional<base::string_name> interned_name = base::string_name::find(name);
  if (!interned_name.has_value()) {
    return {};
  }

  return find_type(*interned_name);
}

type registry::find_type(base::string_name name) const {
  const auto snapshot = capture_snapshot();
  for (const auto& layer : snapshot->layers()) {
    const detail::type_record* record = detail::read_layer_state(*layer, [name](const auto& state) {
      const auto position = state.names.find(name);
      return position != state.names.end() ? position->second : nullptr;
    });
    if (record != nullptr) {
      return detail::type_access::make(this, record, layer);
    }
  }
  return {};
}

bool registry::is_a(type_id id, type_id base_id) const {
  if (!id || !base_id) {
    return false;
  }

  const auto snapshot = capture_snapshot();
  type_id current_id = id;
  while (current_id) {
    if (current_id == base_id) {
      return true;
    }

    const found_record found = find_record(*snapshot, current_id);
    if (found.record == nullptr) {
      return false;
    }

    current_id = found.record->parent_id();
  }

  return false;
}

const void* registry::upcast(type_id id, type_id base_id, const void* value) const {
  if (!id || !base_id || value == nullptr) {
    return nullptr;
  }

  if (id == base_id) {
    return value;
  }

  const auto snapshot = capture_snapshot();
  type_id current_id = id;
  const void* current_value = value;
  while (current_id) {
    const detail::type_record* type = find_record(*snapshot, current_id).record;
    if (type == nullptr) {
      return nullptr;
    }

    const type_id parent_id = type->parent_id();
    if (!parent_id) {
      return nullptr;
    }

    const detail::parent_cast_ops* cast = type->parent_cast();
    if (cast == nullptr || cast->parent != parent_id || cast->const_upcast == nullptr) {
      return nullptr;
    }

    current_value = cast->const_upcast(current_value);
    if (current_value == nullptr) {
      return nullptr;
    }

    if (parent_id == base_id) {
      return current_value;
    }

    current_id = parent_id;
  }

  return nullptr;
}

void* registry::upcast(type_id id, type_id base_id, void* value) const {
  if (!id || !base_id || value == nullptr) {
    return nullptr;
  }

  if (id == base_id) {
    return value;
  }

  const auto snapshot = capture_snapshot();
  type_id current_id = id;
  void* current_value = value;
  while (current_id) {
    const detail::type_record* type = find_record(*snapshot, current_id).record;
    if (type == nullptr) {
      return nullptr;
    }

    const type_id parent_id = type->parent_id();
    if (!parent_id) {
      return nullptr;
    }

    const detail::parent_cast_ops* cast = type->parent_cast();
    if (cast == nullptr || cast->parent != parent_id || cast->mutable_upcast == nullptr) {
      return nullptr;
    }

    current_value = cast->mutable_upcast(current_value);
    if (current_value == nullptr) {
      return nullptr;
    }

    if (parent_id == base_id) {
      return current_value;
    }

    current_id = parent_id;
  }

  return nullptr;
}

std::size_t registry::size() const noexcept {
  const auto snapshot = capture_snapshot();
  std::size_t result = 0;
  for (const auto& layer : snapshot->layers()) {
    result +=
        detail::read_layer_state(*layer, [](const auto& state) { return state.types.size(); });
  }
  return result;
}

} // namespace caors::meta

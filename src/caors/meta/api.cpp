// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/query.h"
#include "caors/meta/registry.h"
#include "caors/meta/type.h"

#include <string_view>

namespace caors::meta {

type find(const registry& registry, type_id id) { return registry.find_type(id); }

type find(base::guid guid) { return find(get_registry(), guid); }

type find(const registry& registry, base::guid guid) { return registry.find_type(guid); }

type find(std::string_view name) { return find(get_registry(), name); }

type find(const registry& registry, std::string_view name) { return registry.find_type(name); }

type find(base::string_name name) { return find(get_registry(), name); }

type find(const registry& registry, base::string_name name) { return registry.find_type(name); }

bool is_a(type_id id, type_id base_id) { return is_a(get_registry(), id, base_id); }

bool is_a(const registry& registry, type_id id, type_id base_id) {
  return registry.is_a(id, base_id);
}

} // namespace caors::meta

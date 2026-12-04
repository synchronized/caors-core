// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/query.h"
#include "caors/meta/registry.h"
#include "caors/meta/type.h"

#include <string_view>

namespace caors::meta {

type find(context& ctx, type_id id) { return ctx.get_registry().find_type(id); }

type find(base::guid guid) { return find(default_context(), guid); }

type find(context& ctx, base::guid guid) { return ctx.get_registry().find_type(guid); }

type find(std::string_view name) { return find(default_context(), name); }

type find(context& ctx, std::string_view name) { return ctx.get_registry().find_type(name); }

type find(base::string_name name) { return find(default_context(), name); }

type find(context& ctx, base::string_name name) { return ctx.get_registry().find_type(name); }

bool is_a(type_id id, type_id base_id) { return is_a(default_context(), id, base_id); }

bool is_a(context& ctx, type_id id, type_id base_id) {
  return ctx.get_registry().is_a(id, base_id);
}

} // namespace caors::meta

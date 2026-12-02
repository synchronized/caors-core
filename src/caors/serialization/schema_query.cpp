// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/serialization/schema_query.h"

#include "../meta/detail/registry_state.h"
#include "caors/meta/context.h"

namespace caors::serialization {

schema_view find_schema(meta::type type) noexcept {
  if (!type.registered())
    return {};
  if (auto* schema = type.metadata().find<type_schema>())
    return {type, schema};
  // 兼容手工按旧能力键登记的模块。
  return {type, static_cast<const type_schema*>(meta::detail::find_type_capability(
                    type, meta::capability_key_of<schema_capability>()))};
}

bool contains(meta::type type) { return find_schema(type).valid(); }

std::size_t size(meta::context& context) noexcept {
  const auto snapshot = meta::detail::registry_access::snapshot(context.get_registry());
  const auto legacy_key = meta::capability_key_of<schema_capability>();
  std::size_t count = 0;
  for (const auto& layer : snapshot->layers()) {
    meta::detail::read_layer_state(*layer, [&](const auto& state) {
      for (const auto& [id, record] : state.types) {
        if (record && (record->metadata().template find<type_schema>() ||
                       record->contains_capability(legacy_key)))
          ++count;
      }
    });
  }
  return count;
}

std::size_t size() noexcept { return size(meta::default_context()); }

} // namespace caors::serialization

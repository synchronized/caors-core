// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/property_record.h"
#include "caors/meta/query.h"

namespace caors::meta::detail {

template <typename Property>
property_record make_global_property_record(std::string_view name, Property* pointer,
                                            memory_resource* resource) {
  using V = std::remove_cv_t<Property>;
  if (!pointer || !resolve_native_type<V>(nullptr))
    return {};
  static constexpr auto ops = [] {
    property_ops table{};
    table.value = &resolve_native_type<V>;
    table.borrow_const = [](const void* state, const void*) -> const void* {
      return *static_cast<Property* const*>(state);
    };
    if constexpr (!std::is_const_v<Property>)
      table.borrow_mutable = [](const void* state, void*) -> void* {
        return *static_cast<Property* const*>(state);
      };
    return table;
  }();
  return {string_name{name},
          ops,
          property_storage_kind::global,
          ops.borrow_mutable != nullptr,
          resource,
          pointer,
          0};
}

} // namespace caors::meta::detail

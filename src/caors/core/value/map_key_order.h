// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_CORE_VALUE_MAP_KEY_ORDER_H_
#define CAORS_CORE_VALUE_MAP_KEY_ORDER_H_

#include "caors/core/value/value.h"

namespace caors::core::detail {
inline bool map_key_less(const value& a, const value& b) noexcept {
  if (a.kind() != b.kind())
    return a.kind() < b.kind();
  switch (a.kind()) {
  case value_kind::boolean:
    return *a.get_if<bool>() < *b.get_if<bool>();
  case value_kind::int64:
    return *a.get_if<std::int64_t>() < *b.get_if<std::int64_t>();
  case value_kind::uint64:
    return *a.get_if<std::uint64_t>() < *b.get_if<std::uint64_t>();
  case value_kind::guid:
    return *a.get_if<base::guid>() < *b.get_if<base::guid>();
  case value_kind::string:
    return *a.as_string() < *b.as_string();
  default:
    return false;
  }
}
} // namespace caors::core::detail

#endif

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/type_id.h"
#include "detail/native_identity_table.h"

namespace caors::base {
type_id detail::intern_runtime_type(const char* name, std::size_t length) noexcept {
  if (!name || length == 0)
    std::terminate();
  return type_id{type_identity_table().insert_legacy({name, length})};
}
} // namespace caors::base

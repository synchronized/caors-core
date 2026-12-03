// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/metadata.h"

namespace caors::meta {

const core::value* metadata_set::find(base::string_name key) const noexcept {
  const auto* named = find<metadata_map>();
  if (!named)
    return nullptr;
  const auto member = named->find(key);
  return member == named->end() ? nullptr : &member->second;
}

} // namespace caors::meta

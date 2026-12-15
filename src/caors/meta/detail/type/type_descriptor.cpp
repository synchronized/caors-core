// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type/descriptor.h"

namespace caors::meta::detail {

bool type_descriptor::matches(const type_descriptor& other) const noexcept {
  if (native_record.id != other.native_record.id || size != other.size ||
      alignment != other.alignment || bool(storage) != bool(other.storage) ||
      (storage && (bool(storage->copy_construct) != bool(other.storage->copy_construct) ||
                   bool(storage->relocate_nothrow) != bool(other.storage->relocate_nothrow))) ||
      bool(native.value_construct) != bool(other.native.value_construct) ||
      bool(native.copy_assign) != bool(other.native.copy_assign) ||
      bool(native.move_assign) != bool(other.native.move_assign) ||
      bool(borrowed_text) != bool(other.borrowed_text) ||
      intrinsic.size() != other.intrinsic.size())
    return false;
  for (std::size_t index = 0; index < intrinsic.size(); ++index) {
    const auto& lhs = intrinsic[index];
    const auto& rhs = other.intrinsic[index];
    if (lhs.key != rhs.key || (lhs.data != nullptr) != (rhs.data != nullptr)) {
      return false;
    }
  }

  return true;
}

const void* type_descriptor::find_capability(type_id key) const noexcept {
  if (!key) {
    return nullptr;
  }

  for (const auto& entry : intrinsic) {
    if (entry.key == key && entry.data != nullptr) {
      return entry.data;
    }
  }

  return nullptr;
}

} // namespace caors::meta::detail

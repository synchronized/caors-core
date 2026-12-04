// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/native_type_descriptor.h"

namespace caors::meta::detail {

bool native_type_descriptor::matches(const native_type_descriptor& other) const noexcept {
  if (id != other.id || size != other.size || alignment != other.alignment ||
      bool(storage) != bool(other.storage) ||
      (storage && (bool(storage->copy_construct) != bool(other.storage->copy_construct) ||
                   bool(storage->relocate_nothrow) != bool(other.storage->relocate_nothrow))) ||
      bool(native.value_construct) != bool(other.native.value_construct) ||
      bool(native.copy_assign) != bool(other.native.copy_assign) ||
      bool(native.move_assign) != bool(other.native.move_assign) || wrapper != other.wrapper ||
      nullable != other.nullable || wrapped_id != other.wrapped_id ||
      bool(wrapped_type) != bool(other.wrapped_type) || intrinsic.size() != other.intrinsic.size())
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

const void* native_type_descriptor::find_capability(cap::capability_key key) const noexcept {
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

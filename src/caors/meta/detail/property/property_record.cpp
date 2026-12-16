// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/property/property_record.h"
#include "caors/meta/property.h"

namespace caors::meta::detail {

property_permissions property_record::permissions(type native) const noexcept {
  const auto* storage = native.storage_ops();
  const auto* native_ops = native.native_ops();
  const bool setter = ops->set_copy || ops->set_move;
  return {ops->borrow_const ? storage && storage->copy_construct : ops->read != nullptr,
          ops->borrow_const != nullptr,
          allows_mutable_borrow,
          setter ? ops->set_copy != nullptr
                 : allows_mutable_borrow && native_ops && native_ops->copy_assign,
          setter ? ops->set_move != nullptr
                 : allows_mutable_borrow && native_ops && native_ops->move_assign,
          setter};
}

result<any> property_record::read(const void* object, type native,
                                caors::memory_resource* resource) const {
  if (object || kind == property_storage_kind::global) {
    if (ops->read)
      return ops->read(global_, object, native, resource);
    if (const void* ref = borrow_const(object)) {
      auto value = any::copy_from_raw(native, ref, resource);
      if (value)
        return value;
    }
  }
  return unexpected{error{registration_errc::invalid_field}};
}

result<void> property_record::set_copy(void* object, const void* source, type native) const {
  if (ops->set_copy)
    return ops->set_copy(global_, object, source);
  if (!ops->set_move) {
    if (auto* dest = borrow(object))
      if (auto* native_ops = native.native_ops();
          native_ops && native_ops->copy_assign &&
          (dest == source || native_ops->copy_assign(dest, source)))
        return {};
  }
  return unexpected{error{registration_errc::invalid_field}};
}

result<void> property_record::set_move(void* object, void* source, type native) const {
  if (ops->set_move)
    return ops->set_move(global_, object, source);
  if (!ops->set_copy) {
    if (auto* dest = borrow(object))
      if (auto* native_ops = native.native_ops();
          native_ops && native_ops->move_assign && native_ops->move_assign(dest, source))
        return {};
  }
  return unexpected{error{registration_errc::invalid_field}};
}

} // namespace caors::meta::detail

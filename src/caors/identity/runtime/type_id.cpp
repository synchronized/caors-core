// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/type_id.h"
#include "native_identity_table.h"

#include "../../detail/process_lifetime.h"
#include "caors/base/assert.h"
#include "caors/memory/memory_tag.h"

namespace caors::identity::detail {
namespace {

struct type_identities {
  native_identity_table table{
      &memory::resource(memory::register_memory_tag("caors.type_identity"))};
};

native_identity_table& type_identity_table() {
  return ::caors::detail::process_lifetime_instance<type_identities>().table;
}

} // namespace

type_id acquire_type(native_type_slot& slot, bool shared) noexcept {
  return type_identity_table().acquire(slot, shared);
}

type_binding bind_type(native_type_slot& slot, type_id id) noexcept {
  return type_identity_table().bind(slot, id);
}

type_id intern_runtime_type(const char* name, std::size_t length) noexcept {
  if (name == nullptr) {
    CAORS_FATAL("原生类型名称为空");
  }
  return type_id{type_identity_table().intern({name, length})};
}
} // namespace caors::identity::detail

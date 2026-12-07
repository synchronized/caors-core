// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/runtime/type_id.h"
#include "native_identity_table.h"

#include "../../detail/process_lifetime.h"
#include "caors/base/assert.h"
#include "caors/memory/heap/memory_tag.h"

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

type_id intern_runtime_type(const char* name, std::size_t length) noexcept {
  if (name == nullptr) {
    CAORS_FATAL("原生类型名称为空");
  }
  return type_id{type_identity_table().intern({name, length})};
}
} // namespace caors::identity::detail

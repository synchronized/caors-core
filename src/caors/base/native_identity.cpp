// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "detail/native_identity_table.h"

#include "../detail/process_lifetime.h"
#include "caors/base/memory_resource.h"

namespace caors::base::detail {
namespace {

struct type_identities {
  native_identity_table table{&resource(register_memory_tag("caors.type_identity"))};
};

} // namespace

native_identity_table& type_identity_table() {
  return ::caors::detail::process_lifetime_instance<type_identities>().table;
}

native_registration intern_native_identity(const char* key, std::size_t length,
                                           native_identity_descriptor descriptor) {
  if (!key || length < 2 || key[0] != '!')
    return {0, native_identity_status::invalid};
  return type_identity_table().insert({key, length}, descriptor);
}

} // namespace caors::base::detail

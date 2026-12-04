// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/base/type_id_debug.h"
#include "detail/native_identity_table.h"

#include "../detail/process_lifetime.h"
#include "caors/base/assert.h"
#include "caors/base/memory_resource.h"

namespace caors::base::detail {
namespace {

struct type_identities {
  native_identity_table table{&resource(register_memory_tag("caors.type_identity"))};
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
} // namespace caors::base::detail

namespace caors::base {

vector<identity_debug_record> identity_debug_snapshot() {
  const auto names = detail::type_identity_table().names();
  vector<identity_debug_record> records;
  records.reserve(names.size());
  for (const auto name : names) {
    records.push_back({type_id{records.size() + std::uint64_t{1}}, string{name}});
  }
  return records;
}

std::string_view find_identity_debug_name(type_id id) noexcept {
  return detail::type_identity_table().find_name(id.value());
}

type_id find_identity_debug_id(std::string_view canonical_name) noexcept {
  return type_id{detail::type_identity_table().find_id(canonical_name)};
}

} // namespace caors::base

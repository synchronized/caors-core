// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/identity_id.h"

#include "../../base/detail/native_identity_table.h"

#include <utility>

namespace caors::meta {

vector<identity_debug_record> identity_debug_snapshot() {
  const auto names = base::detail::type_identity_table().names();
  auto records = make_vector<identity_debug_record>(&memory::process_resource());
  records.reserve(names.size());
  for (const auto name : names) {
    auto text = make_string(&memory::process_resource());
    text.assign(name.data(), name.size());
    records.push_back({type_id{records.size() + std::uint64_t{1}}, std::move(text)});
  }
  return records;
}

std::string_view find_identity_debug_name(type_id id) noexcept {
  return base::detail::type_identity_table().find_name(id.value());
}

type_id find_identity_debug_id(std::string_view canonical_name) noexcept {
  return type_id{base::detail::type_identity_table().find_id(canonical_name)};
}

} // namespace caors::meta

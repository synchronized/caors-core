// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/detail/type_identity.h"

#include "../../base/detail/native_identity_table.h"
#include "../../detail/process_lifetime.h"

#include "caors/base/memory_resource.h"

#include "caors/core/containers.h"
#include "caors/meta/capability_traits.h"
#include "caors/meta/identity_id.h"

#include <exception>
#include <string_view>

namespace caors::meta::detail {
namespace {

using base::detail::native_identity_table;

struct capability_identities {
  native_identity_table table{
      &base::resource(base::register_memory_tag("caors.capability_identity"))};
};

template <typename Domain> native_identity_table& table(Domain domain) {
  if (domain == Domain::capability)
    return ::caors::detail::process_lifetime_instance<capability_identities>().table;
  return base::detail::type_identity_table();
}

} // namespace

std::uint64_t get_or_create_identity_id(identity_domain domain, const char* canonical_name,
                                        std::size_t length) noexcept {
  if (canonical_name == nullptr) {
    std::terminate();
  }
  return table(domain).insert_legacy(std::string_view{canonical_name, length});
}

type_id get_or_create_type_id(const char* canonical_name, std::size_t length) noexcept {
  return type_id{get_or_create_identity_id(identity_domain::type, canonical_name, length)};
}

capability_id get_or_create_capability_id(const char* canonical_name, std::size_t length) noexcept {
  return capability_id{
      get_or_create_identity_id(identity_domain::capability, canonical_name, length)};
}

vector<identity_debug_record> identity_debug_snapshot_impl(identity_debug_domain domain) {
  const auto names = table(domain).names();
  auto records = make_vector<identity_debug_record>(&memory::process_resource());
  records.reserve(names.size());
  for (const auto name : names) {
    auto text = make_string(&memory::process_resource());
    text.assign(name.data(), name.size());
    records.push_back({domain, records.size() + std::uint64_t{1}, std::move(text)});
  }
  return records;
}

vector<identity_debug_record> identity_debug_snapshot_impl() {
  auto records = make_vector<identity_debug_record>(&memory::process_resource());
  auto type_records = identity_debug_snapshot_impl(identity_debug_domain::type);
  auto capability_records = identity_debug_snapshot_impl(identity_debug_domain::capability);
  records.reserve(type_records.size() + capability_records.size());
  for (auto& record : type_records) {
    records.push_back(std::move(record));
  }
  for (auto& record : capability_records) {
    records.push_back(std::move(record));
  }
  return records;
}

std::string_view find_identity_debug_name_impl(identity_debug_domain domain,
                                               std::uint64_t id) noexcept {
  return table(domain).find_name(id);
}

std::uint64_t find_identity_debug_id_impl(identity_debug_domain domain,
                                          std::string_view canonical_name) noexcept {
  return table(domain).find_id(canonical_name);
}

} // namespace caors::meta::detail

namespace caors::meta {

vector<identity_debug_record> identity_debug_snapshot(identity_debug_domain domain) {
  return detail::identity_debug_snapshot_impl(domain);
}

vector<identity_debug_record> identity_debug_snapshot() {
  return detail::identity_debug_snapshot_impl();
}

std::string_view find_identity_debug_name(identity_debug_domain domain, std::uint64_t id) noexcept {
  return detail::find_identity_debug_name_impl(domain, id);
}

std::uint64_t find_identity_debug_id(identity_debug_domain domain,
                                     std::string_view canonical_name) noexcept {
  return detail::find_identity_debug_id_impl(domain, canonical_name);
}

} // namespace caors::meta

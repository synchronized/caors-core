// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/type_access.h"
#include "caors/meta/value/any_ref.h"
#include "registry_state.h"

namespace caors::meta::detail {

// 调用方已核对注册代。冻结时的继承路径只适用于查找该成员的宿主类型。
template <cap::access A>
auto base_address(const registry& registry, type_id owner, const basic_any_ref<A>& host,
                  const member_path* path) -> decltype(host.data()) {
  const auto host_id = host.get_type().id();
  if (!path || path->host != host_id)
    return registry.upcast(host_id, owner, host.data());
  if (!path->castable)
    return nullptr;
  auto* address = host.data();
  for (const auto& cast : registry_access::state(registry)->cast_path(*path)) {
    if constexpr (A == cap::access::read_write)
      address = cast.mutable_upcast(address);
    else
      address = cast.const_upcast(address);
    if (!address)
      break;
  }
  return address;
}

template <cap::access A>
auto member_address(const meta::type& owner, const basic_any_ref<A>& host, const member_path* path)
    -> decltype(host.data()) {
  if (!host)
    return nullptr;
  const auto host_type = host.get_type();
  if (!owner || owner.same_context_type(host_type))
    return host.data();
  const auto* registry = type_access::registry_of(owner);
  if (!registry || registry != type_access::registry_of(host_type))
    return nullptr;
  return base_address(*registry, owner.id(), host, path);
}

} // namespace caors::meta::detail

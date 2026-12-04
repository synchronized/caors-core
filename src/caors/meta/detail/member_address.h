// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#ifndef CAORS_META_DETAIL_MEMBER_ADDRESS_H_
#define CAORS_META_DETAIL_MEMBER_ADDRESS_H_

#include "caors/meta/detail/type_access.h"
#include "caors/meta/registry.h"
#include "caors/meta/value/any_ref.h"

namespace caors::meta::detail {

// 成员调用在宿主所属注册代校验声明类型，并按登记的继承关系调整子对象地址。
template <cap::access A>
const void* member_address(const meta::type& owner, const basic_any_ref<A>& host) {
  if (!host)
    return nullptr;
  if (!owner)
    return host.data();
  if (owner.same_context_type(host.get_type()))
    return host.data();
  const auto* registry = detail::type_access::registry_of(owner);
  if (!registry || registry != detail::type_access::registry_of(host.get_type()))
    return nullptr;
  return registry->upcast(host.get_type().id(), owner.id(), host.data());
}

inline void* mutable_member_address(const meta::type& owner, const any_ref& host) {
  return host.writable() ? const_cast<void*>(member_address(owner, host)) : nullptr;
}

} // namespace caors::meta::detail

#endif

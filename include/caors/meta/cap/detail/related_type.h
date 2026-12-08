// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/meta/detail/type/descriptor_fwd.h"
#include "caors/meta/detail/type/access.h"
#include "caors/meta/detail/type/resolve_native_type.h"
namespace caors::meta::cap::detail {
/** @brief 在宿主所属注册代延迟解析关联的原生类型。 */
template <typename T> meta::type related_type(const meta::type& owner) noexcept {
  return owner ? meta::detail::resolve_native_type<T>(meta::detail::type_access::registry_of(owner))
               : meta::type{};
}
} // namespace caors::meta::cap::detail
